#include <glad/gl.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <graphics.h>
#include <Scene.h>
#include <Terrain.h>
#include <Grass.h>
#include <Texture.h>
#include <Framebuffer.h>
#include <TimestampQuery.h>
#include <ImGuiRenderer.h>

#include <imgui/imgui.h>

#include <iostream>
#include <vector>
#include <filesystem>

using namespace OM3D;


static float delta_time = 0.0f;
static float sun_altitude = 45.0f;
static float sun_azimuth = 45.0f;
static float sun_intensity = 7.0f;
static float sun_bias = 0.0f;
static float ibl_intensity = 1.0f;
static float exposure = 0.33f;

static std::unique_ptr<Scene> scene;
static std::shared_ptr<Texture> envmap;
static DebugState debugState = LIGHTING;

static std::string render_path = "bistro.glb";

static bool grass_enabled = false;
static bool show_grass = true;
static std::unique_ptr<Terrain> terrain;
static std::unique_ptr<Grass> grass;

namespace OM3D {
extern bool audit_bindings_before_draw;
extern bool enable_prepass;
extern bool g_buffer_enabled;
}

void parse_args(int argc, char** argv) {
    for(int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];

        if(arg == "--validate") {
            OM3D::audit_bindings_before_draw = true;
        } else if(arg == "--z-prepass") {
            OM3D::enable_prepass = true;
        } else if(arg == "--g-buffer") {
            OM3D::g_buffer_enabled = true;
        } else if(arg == "--grass") {
            grass_enabled = true;
            OM3D::g_buffer_enabled = true;
        } else if(arg == "--scene" || arg == "-s") {
            if (i == argc - 1)
            {
                std::cerr << "Scene path argument forgotten. Defaulting to " << render_path << std::endl;
                return;
            }
            render_path = argv[++i];
        }else {
            std::cerr << "Unknown argument \"" << arg << "\"" << std::endl;
        }
    }
}

void glfw_check(bool cond) {
    if(!cond) {
        const char* err = nullptr;
        glfwGetError(&err);
        std::cerr << "GLFW error: " << err << std::endl;
        std::exit(EXIT_FAILURE);
    }
}

void update_delta_time() {
    static double time = 0.0;
    const double new_time = program_time();
    delta_time = float(new_time - time);
    time = new_time;
}

void process_inputs(GLFWwindow* window, Camera& camera) {
    static glm::dvec2 mouse_pos;

    glm::dvec2 new_mouse_pos;
    glfwGetCursorPos(window, &new_mouse_pos.x, &new_mouse_pos.y);

    {
        glm::vec3 movement = {};
        if(glfwGetKey(window, 'W') == GLFW_PRESS) {
            movement += camera.forward();
        }
        if(glfwGetKey(window, 'S') == GLFW_PRESS) {
            movement -= camera.forward();
        }
        if(glfwGetKey(window, 'D') == GLFW_PRESS) {
            movement += camera.right();
        }
        if(glfwGetKey(window, 'A') == GLFW_PRESS) {
            movement -= camera.right();
        }
        if(glfwGetKey(window, 'E') == GLFW_PRESS) {
            movement += camera.up();
        }
        if(glfwGetKey(window, 'Q') == GLFW_PRESS) {
            movement -= camera.up();
        }

        float speed = 10.0f;
        if(glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) {
            speed *= 10.0f;
        }

        if(movement.length() > 0.0f) {
            const glm::vec3 new_pos = camera.position() + movement * delta_time * speed;
            camera.set_view(glm::lookAt(new_pos, new_pos + camera.forward(), camera.up()));
        }
    }

    if(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
        const glm::vec2 delta = glm::vec2(mouse_pos - new_mouse_pos) * 0.01f;
        if(delta.length() > 0.0f) {
            glm::mat4 rot = glm::rotate(glm::mat4(1.0f), delta.x, glm::vec3(0.0f, 1.0f, 0.0f));
            rot = glm::rotate(rot, delta.y, camera.right());
            camera.set_view(glm::lookAt(camera.position(), camera.position() + (glm::mat3(rot) * camera.forward()), (glm::mat3(rot) * camera.up())));
        }
    }

    {
        int width = 0;
        int height = 0;
        glfwGetWindowSize(window, &width, &height);
        camera.set_ratio(float(width) / float(height));
    }

    mouse_pos = new_mouse_pos;
}

void load_envmap(const std::string& filename) {
    if(auto res = TextureData::from_file(filename); res.is_ok) {
        envmap = std::make_shared<Texture>(Texture::cubemap_from_equirec(res.value));
        scene->set_envmap(envmap);
    } else {
        std::cerr << "Unable to load envmap (" << filename << ")" << std::endl;
    }
}

void load_scene(const std::string& filename) {
    if(auto res = Scene::from_gltf(filename); res.is_ok) {
        scene = std::move(res.value);
        grass = nullptr;
        terrain = nullptr;
        scene->set_envmap(envmap);
        scene->set_ibl_intensity(ibl_intensity);
        scene->set_sun(sun_altitude, sun_azimuth, glm::vec3(sun_intensity));
    } else {
        std::cerr << "Unable to load scene (" << filename << ")" << std::endl;
    }
}

std::vector<std::string> list_data_files(Span<const std::string> extensions = {}) {
    std::vector<std::string> files;
    for(auto&& entry : std::filesystem::directory_iterator(data_path)) {
        if(entry.status().type() == std::filesystem::file_type::regular) {
            const auto ext = entry.path().extension();

            bool ext_match = extensions.is_empty();
            for(const std::string& e : extensions) {
                ext_match |= (ext == e);
            }

            if(ext_match) {
                files.emplace_back(entry.path().string());
            }
        }
    }
    return files;
}

template<typename F>
bool load_file_window(Span<std::string> files, F&& load_func) {
    char buffer[1024] = {};
    if(ImGui::InputText("Load file", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue)) {
        load_func(buffer);
        return true;
    }

    if(!files.is_empty()) {
        for(const std::string& p : files) {
            const auto abs = std::filesystem::absolute(p).string();
            if(ImGui::MenuItem(abs.c_str())) {
                load_func(p);
                return true;
            }
        }
    }

    return false;
}

void grass_menu() {
    GrassSettings& settings = grass->settings();
    const GrassStats& stats = grass->stats();

    ImGui::Text("%.2fM blades in the field", stats.total_blades / 1000000.0f);
    ImGui::Text("%uk blades drawn (%uk high LOD, %uk low LOD)",
        (stats.high_lod_blades + stats.low_lod_blades) / 1000, stats.high_lod_blades / 1000, stats.low_lod_blades / 1000);
    ImGui::Text("%u visible tiles", stats.visible_tiles);
    ImGui::Checkbox("Show grass", &show_grass);

    ImGui::Separator();

    int density = int(settings.groups_per_side);
    ImGui::SliderInt("Density", &density, 1, 12, "%d", ImGuiSliderFlags_AlwaysClamp);
    settings.groups_per_side = u32(density);
    ImGui::DragFloat("Blade height", &settings.blade_height, 0.01f, 0.1f, 2.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat("Blade width", &settings.blade_width, 0.001f, 0.005f, 0.2f, "%.3f m", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat("Clump size", &settings.clump_size, 0.01f, 0.1f, 5.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Clump strength", &settings.clump_strength, 0.0f, 1.0f);

    ImGui::Separator();

    ImGui::DragFloat("LOD distance", &settings.lod_distance, 0.5f, 0.0f, 300.0f, "%.0f m", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat("Thinning start", &settings.density_start, 0.5f, 0.0f, 300.0f, "%.0f m", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat("Max distance", &settings.max_distance, 0.5f, 1.0f, 300.0f, "%.0f m", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Density at max distance", &settings.min_density, 0.0f, 1.0f);

    ImGui::Separator();

    const char* wind_modes[] = {"None", "Uniform", "Realistic"};
    int wind_mode = int(settings.wind_mode);
    ImGui::Combo("Wind", &wind_mode, wind_modes, 3);
    settings.wind_mode = WindMode(wind_mode);
    ImGui::SliderFloat("Wind strength", &settings.wind_strength, 0.0f, 3.0f);
    ImGui::SliderFloat("Wind direction", &settings.wind_angle, 0.0f, 360.0f, "%.0f deg");
    if(settings.wind_mode == WindMode::Realistic) {
        ImGui::SliderFloat("Wind speed", &settings.wind_speed, 0.0f, 30.0f, "%.1f m/s");
        ImGui::DragFloat("Gust size", &settings.gust_size, 0.1f, 1.0f, 100.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("Turbulence", &settings.turbulence, 0.0f, 1.0f);
    }
}

void gui(ImGuiRenderer& imgui) {
    const ImVec4 error_text_color = ImVec4(1.0f, 0.3f, 0.3f, 1.0f);
    const ImVec4 warning_text_color = ImVec4(1.0f, 0.8f, 0.4f, 1.0f);

    static bool open_gpu_profiler = false;

    PROFILE_GPU("GUI");

    imgui.start();
    DEFER(imgui.finish());


    static std::vector<std::string> load_files;

    // ImGui::ShowDemoWindow();

    bool open_scene_popup = false;
    bool load_envmap_popup = false;
    if(ImGui::BeginMainMenuBar()) {
        if(ImGui::BeginMenu("File")) {
            if(ImGui::MenuItem("Open Scene")) {
                open_scene_popup = true;
            }
            if(ImGui::MenuItem("Open Envmap")) {
                load_envmap_popup = true;
            }
            ImGui::EndMenu();
        }

        if(ImGui::BeginMenu("Debug")) {

            const char* items[] = { "DEPTH", "ALBEDO", "NORMAL", "ROUGHNESS", "METALLICITY", "FULL", "LIGHTING"};
            static int item_current = int(LIGHTING);
            ImGui::Combo("State", &item_current, items, 7);
            debugState = DebugState(item_current);
            ImGui::EndMenu();
        }

        if(ImGui::BeginMenu("Lighting")) {
            ImGui::DragFloat("Exposure", &exposure, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_Logarithmic);

            ImGui::Separator();

            ImGui::DragFloat("IBL intensity", &ibl_intensity, 0.01f, 0.0f, 1.0f);
            scene->set_ibl_intensity(ibl_intensity);

            ImGui::Separator();

            ImGui::DragFloat("Sun Altitude", &sun_altitude, 0.1f, 0.0f, 90.0f, "%.0f");
            ImGui::DragFloat("Sun Azimuth", &sun_azimuth, 0.1f, 0.0f, 360.0f, "%.0f");
            ImGui::DragFloat("Sun Intensity", &sun_intensity, 0.05f, 0.0f, 100.0f, "%.1f");
            scene->set_sun(sun_altitude, sun_azimuth, glm::vec3(sun_intensity));
            ImGui::DragFloat("Sun Bias", &sun_bias, 0.001f, 0.0f, 1.0f, "%.2f");
            scene->set_sun_bias(sun_bias);

            ImGui::EndMenu();
        }

        if(scene && ImGui::BeginMenu("Scene Info")) {
            ImGui::Text("%u objects", u32(scene->objects().size()));
            ImGui::Text("%u point lights", u32(scene->point_lights().size()));
            ImGui::EndMenu();
        }

        if(grass && ImGui::BeginMenu("Grass")) {
            grass_menu();
            ImGui::EndMenu();
        }

        if(ImGui::MenuItem("GPU Profiler")) {
            open_gpu_profiler = true;
        }

        ImGui::Separator();
        ImGui::TextUnformatted(reinterpret_cast<const char*>(glGetString(GL_RENDERER)));

        ImGui::Separator();
        ImGui::Text("%.2f ms", delta_time * 1000.0f);

#ifdef OM3D_DEBUG
        ImGui::Separator();
        ImGui::TextColored(warning_text_color, ICON_FA_BUG " (DEBUG)");
#endif

        if(!bindless_enabled()) {
            ImGui::Separator();
            ImGui::TextColored(error_text_color, ICON_FA_EXCLAMATION_TRIANGLE " Bindless textures not supported");
        }
        ImGui::EndMainMenuBar();
    }

    if(open_scene_popup) {
        ImGui::OpenPopup("###openscenepopup");

        const std::array<std::string, 2> extensions = {".gltf", ".glb"};
        load_files = list_data_files(extensions);
    }

    if(ImGui::BeginPopup("###openscenepopup", ImGuiWindowFlags_AlwaysAutoResize)) {
        if(load_file_window(load_files, load_scene)) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    if(load_envmap_popup) {
        ImGui::OpenPopup("###openenvmappopup");

        const std::array<std::string, 3> extensions = {".png", ".jpg", ".tga"};
        load_files = list_data_files(extensions);
    }

    if(ImGui::BeginPopup("###openenvmappopup", ImGuiWindowFlags_AlwaysAutoResize)) {
        if(load_file_window(load_files, load_envmap)) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    if(open_gpu_profiler) {
        if(ImGui::Begin(ICON_FA_CLOCK " GPU Profiler")) {
            const ImGuiTableFlags table_flags =
                ImGuiTableFlags_SortTristate |
                ImGuiTableFlags_NoSavedSettings |
                ImGuiTableFlags_SizingFixedFit |
                ImGuiTableFlags_BordersInnerV |
                ImGuiTableFlags_Resizable |
                ImGuiTableFlags_RowBg;

            ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(1, 1, 1, 0.01f));
            DEFER(ImGui::PopStyleColor());

            if(ImGui::BeginTable("##timetable", 3, table_flags)) {
                ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("CPU (ms)", ImGuiTableColumnFlags_NoResize, 70.0f);
                ImGui::TableSetupColumn("GPU (ms)", ImGuiTableColumnFlags_NoResize, 70.0f);
                ImGui::TableHeadersRow();

                std::vector<u32> indents;
                for(const auto& zone : retrieve_profile()) {
                    auto color_from_time = [](float time) {
                        const float t = std::min(time / 0.008f, 1.0f); // 8ms = red
                        return ImVec4(t, 1.0f - t, 0.0f, 1.0f);
                    };

                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(zone.name.data());

                    ImGui::TableSetColumnIndex(1);
                    ImGui::PushStyleColor(ImGuiCol_Text, color_from_time(zone.cpu_time));
                    ImGui::Text("%.2f", zone.cpu_time * 1000.0f);

                    ImGui::TableSetColumnIndex(2);
                    ImGui::PushStyleColor(ImGuiCol_Text, color_from_time(zone.gpu_time));
                    ImGui::Text("%.2f", zone.gpu_time * 1000.0f);

                    ImGui::PopStyleColor(2);

                    if(!indents.empty() && --indents.back() == 0) {
                        indents.pop_back();
                        ImGui::Unindent();
                    }

                    if(zone.contained_zones) {
                        indents.push_back(zone.contained_zones);
                        ImGui::Indent();
                    }
                }

                ImGui::EndTable();
            }
        }
        ImGui::End();
    }
}

void load_grass_scene() {
    terrain = std::make_unique<Terrain>(160.0f, 321);
    grass = std::make_unique<Grass>(*terrain);

    sun_bias = 0.4f;
    sun_altitude = 40.0f;

    scene = std::make_unique<Scene>();
    scene->add_object(terrain->create_object());
    scene->set_ibl_intensity(ibl_intensity);
    scene->set_sun(sun_altitude, sun_azimuth, glm::vec3(sun_intensity));
    scene->set_sun_bias(sun_bias);

    const glm::vec3 position = glm::vec3(0.0f, terrain->height(glm::vec2(0.0f)) + 2.0f, 0.0f);
    scene->camera().set_view(glm::lookAt(position, position + glm::vec3(1.0f, -0.15f, 0.6f), glm::vec3(0.0f, 1.0f, 0.0f)));

    load_envmap(std::string(data_path) + "pretoria_gardens.jpg");
}

MeshData create_sphere_mesh() {
    const u32 rings = 16;
    const u32 sectors = 32;

    MeshData mesh;
    for(u32 r = 0; r <= rings; ++r) {
        for(u32 s = 0; s <= sectors; ++s) {
            const float theta = float(r) / float(rings) * glm::pi<float>();
            const float phi = float(s) / float(sectors) * glm::two_pi<float>();
            Vertex vertex{};
            vertex.position = glm::vec3(std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi));
            vertex.normal = vertex.position;
            mesh.vertices.emplace_back(vertex);
        }
    }
    
    for(u32 r = 0; r != rings; ++r) {
        for(u32 s = 0; s != sectors; ++s) {
            const u32 i = r * (sectors + 1) + s;
            const u32 below = i + sectors + 1;
            for(const u32 index : {i, i + 1, below, i + 1, below + 1, below}) {
                mesh.indices.push_back(index);
            }
        }
    }
    return mesh;
}

void load_default_scene() {
    if(grass_enabled) {
        load_grass_scene();
        return;
    }

    // -s accepts either a path (absolute or relative to the working directory) or a file name inside data/
    const std::string scene_path = std::filesystem::exists(render_path) ? render_path : std::string(data_path) + render_path;
    load_scene(scene_path);
    if(!scene) {
        std::cerr << "Fatal: no scene loaded, exiting" << std::endl;
        std::exit(1);
    }
    load_envmap(std::string(data_path) + "pretoria_gardens.jpg");

    // Add lights
    {
        PointLight light;
        light.set_position(glm::vec3(1.0f, 2.0f, 4.0f));
        light.set_color(glm::vec3(0.0f, 50.0f, 0.0f));
        light.set_radius(100.0f);
        scene->add_light(std::move(light));
    }
    {
        PointLight light;
        light.set_position(glm::vec3(1.0f, 2.0f, -4.0f));
        light.set_color(glm::vec3(50.0f, 0.0f, 0.0f));
        light.set_radius(50.0f);
        scene->add_light(std::move(light));
    }
}

struct RendererState {
    static RendererState create(glm::uvec2 size) {
        RendererState state;

        state.size = size;

        if(state.size.x > 0 && state.size.y > 0) {
            state.depth_texture = Texture(size, ImageFormat::Depth32_FLOAT, WrapMode::Clamp);
            state.shadow_depth_texture = Texture(glm::uvec2(2048, 2048), ImageFormat::Depth32_FLOAT, WrapMode::Clamp, true);
            state.lit_hdr_texture = Texture(size, ImageFormat::RGBA16_FLOAT, WrapMode::Clamp);
            state.tone_mapped_texture = Texture(size, ImageFormat::RGBA8_UNORM, WrapMode::Clamp);
            state.tone_map_framebuffer = Framebuffer(nullptr, std::array{&state.tone_mapped_texture});
            state.main_framebuffer = Framebuffer(&state.depth_texture, std::array{&state.lit_hdr_texture});
            state.z_prepass_framebuffer = Framebuffer(&state.depth_texture);
            state.shadow_map_framebuffer = Framebuffer(&state.shadow_depth_texture);

            // G-Buffer Definition
            state.albedo_tex = Texture(size, ImageFormat::RGBA8_sRGB, WrapMode::Clamp);
            state.norm_tex = Texture(size, ImageFormat::RGBA8_UNORM, WrapMode::Clamp);
            state.light_texture = Texture(size, ImageFormat::RGBA16_FLOAT, WrapMode::Clamp);
            // 3rd target: emissive, written straight into the HDR light texture
            state.G_buffer = Framebuffer(
                &state.depth_texture,
                std::array{
                    &state.albedo_tex,
                    &state.norm_tex,
                    &state.light_texture,
                }
            );

            // Shares the G-buffer depth: used for the light volume depth test (depth writes stay disabled)
            state.light_buffer = Framebuffer(&state.depth_texture, std::array{&state.light_texture});
        }

        return state;
    }

    glm::uvec2 size = {};

    Texture depth_texture;
    Texture shadow_depth_texture;
    Texture lit_hdr_texture;
    Texture tone_mapped_texture;

    Framebuffer main_framebuffer;
    Framebuffer tone_map_framebuffer;
    Framebuffer shadow_map_framebuffer;
    Framebuffer z_prepass_framebuffer;

    // G-Buffer Declaration
    Texture norm_tex;
    Texture albedo_tex;
    Framebuffer G_buffer;

    // Light Declaration
    Texture light_texture;
    Framebuffer light_buffer;
};





int main(int argc, char** argv) {
    DEBUG_ASSERT([] { std::cout << "Debug asserts enabled" << std::endl; return true; }());

    parse_args(argc, argv);

    glfw_check(glfwInit());
    DEFER(glfwTerminate());

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);


    GLFWwindow* window = glfwCreateWindow(1600, 900, "OM3D", nullptr, nullptr);
    glfw_check(window);
    DEFER(glfwDestroyWindow(window));

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // Enable vsync
    init_graphics();

    std::unique_ptr<ImGuiRenderer> imgui = std::make_unique<ImGuiRenderer>(window);

    load_default_scene();

    auto tonemap_program = Program::from_files("tonemap.frag", "screen.vert");
    RendererState renderer;

    auto debug_program = Program::from_files("g_buffer_render.frag", "screen.vert");

    Material sun_material;
    sun_material.set_program(Program::from_files("light_g_buffer.frag", "screen.vert"));
    sun_material.set_blend_mode(BlendMode::Additive);
    sun_material.set_depth_test_mode(DepthTestMode::None);
    sun_material.set_depth_write(false);

    Material point_light_material;
    point_light_material.set_program(Program::from_files("point_light.frag", "basic.vert"));
    point_light_material.set_blend_mode(BlendMode::Additive);
    point_light_material.set_cull_front_faces(true);
    point_light_material.set_depth_test_mode(DepthTestMode::Reversed);
    point_light_material.set_depth_write(false);

    const auto sphere_data = load_first_mesh_data(std::string(data_path) + "sphere.glb");
    const StaticMesh light_sphere(sphere_data.is_ok ? sphere_data.value : create_sphere_mesh());

    for(;;) {
        glfwPollEvents();
        if(glfwWindowShouldClose(window) || glfwGetKey(window, GLFW_KEY_ESCAPE)) {
            break;
        }

        process_profile_markers();

        {
            int width = 0;
            int height = 0;
            glfwGetWindowSize(window, &width, &height);

            if(renderer.size != glm::uvec2(width, height)) {
                renderer = RendererState::create(glm::uvec2(width, height));
            }
        }

        update_delta_time();

        if(const auto& io = ImGui::GetIO(); !io.WantCaptureMouse && !io.WantCaptureKeyboard) {
            process_inputs(window, scene->camera());
        }

        // Draw everything
        {
            PROFILE_GPU("Frame");

            const bool draw_grass = grass && show_grass;
            if(draw_grass) {
                glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Grass Generation");
                grass->update(delta_time);
                grass->generate(scene->camera(), renderer.size.y);
                glPopDebugGroup();
            }

            // Z-Prepass
            if (OM3D::enable_prepass) {
                glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Z-Prepass");
                renderer.z_prepass_framebuffer.bind(true, false);
                scene->render_prepass(Z_PREPASS);
                glPopDebugGroup();
            }
            if (OM3D::g_buffer_enabled) {
                {
                    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "G-Buffer");
                    renderer.G_buffer.bind(!OM3D::enable_prepass, true);
                    const float black[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                    glClearBufferfv(GL_COLOR, 2, black);
                    scene->render_prepass(G_BUFFER_DEFERRED);
                    if(draw_grass) {
                        grass->render();
                    }
                    glPopDebugGroup();
                }
                {
                    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Shadow Map");
                    renderer.shadow_map_framebuffer.bind(true, false);
                    scene->render_shadow_map();
                    glPopDebugGroup();
                }
                {
                    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Light Pass");
                    renderer.light_buffer.bind(false, false);
                    renderer.albedo_tex.bind(0);
                    renderer.norm_tex.bind(1);
                    renderer.depth_texture.bind(2);
                    renderer.shadow_depth_texture.bind(6);
                    scene->render_sun_light(sun_material);
                    scene->render_point_lights(point_light_material, light_sphere);
                    glPopDebugGroup();
                }
                {
                    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Transparent Forward");
                    renderer.light_buffer.bind(false, false);
                    renderer.shadow_depth_texture.bind(6);
                    scene->render_transparent();
                    glPopDebugGroup();
                }
                {
                    renderer.tone_map_framebuffer.bind(false, true);
                    if (debugState == LIGHTING) {
                        glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "ToneMap");
                        tonemap_program->bind();
                        tonemap_program->set_uniform(HASH("exposure"), exposure);
                        renderer.light_texture.bind(0);
                    } else {
                        glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "G-Buffer Debug");
                        debug_program->bind();
                        debug_program->set_uniform(HASH("display_step"), u32(debugState));
                        renderer.albedo_tex.bind(0);
                        renderer.norm_tex.bind(1);
                        renderer.depth_texture.bind(2);
                    }
                    draw_full_screen_triangle();
                    glPopDebugGroup();
                }
            } else {
                // Shadow Map -- TODO: Draw it once
                {
                    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Shadow Map");
                    renderer.shadow_map_framebuffer.bind(true, false);
                    scene->render_shadow_map();
                    glPopDebugGroup();
                }
                // Main draw
                {
                    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Main Draw");
                    renderer.shadow_depth_texture.bind(6);
                    renderer.main_framebuffer.bind(!OM3D::enable_prepass, true);
                    scene->render();
                    glPopDebugGroup();
                }
                // Tonemap
                {
                    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "ToneMap");
                    renderer.tone_map_framebuffer.bind(false, true);
                    tonemap_program->bind();
                    tonemap_program->set_uniform(HASH("exposure"), exposure);
                    renderer.lit_hdr_texture.bind(0);
                    draw_full_screen_triangle();
                    glPopDebugGroup();
                }
            }
            // Blit to screen
            {
                glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "Blit");
                blit_to_screen(renderer.tone_mapped_texture);
                glPopDebugGroup();
            }

            // Draw GUI on top
            gui(*imgui);
        }

        glfwSwapBuffers(window);
    }


    // destroy scene and child OpenGL objects
    scene = nullptr;
    grass = nullptr;
    terrain = nullptr;
    envmap = nullptr;
    imgui = nullptr;
    tonemap_program = nullptr;
    debug_program = nullptr;
    renderer = {};
    destroy_graphics();
}
