#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "airplane.h"
#include "audio_manager.h"
#include "camera.h"
#include "cloud_system.h"
#include "compute_shader.h"
#include "dynamic_system.h"
#include "engine_consts.h"
#include "game.h"
#include "shader.h"
#include "sprite_renderer.h"
#include "textrender.h"
#include "window.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

static void startImgui(Window& window){
	ImGui::CreateContext();
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
	ImGui::StyleColorsDark();
	ImGui_ImplGlfw_InitForOpenGL(window.window, true);
	ImGui_ImplOpenGL3_Init("#version 150");
}

static void stopImgui(){
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();
}

// Everything in here is gone before the window is closed
static void run(Window& window){
	ComputeShader cloudShader{"shaders/compute.glsl"};
	Shader screenShader{"shaders/screenV.glsl", "shaders/screenF.glsl"};
	Shader terrainShader{"shaders/e_v.glsl", "shaders/e_f.glsl"};
	Shader normalShader{"shaders/normal_viz_v.glsl", "shaders/normal_viz_f.glsl", "shaders/normal_viz.glsl"};
	Shader waterShader{"shaders/w_v.glsl", "shaders/w_f.glsl"};
	Shader airplaneShader{"shaders/model-vshader.glsl", "shaders/model-fshader.glsl"};
	Shader textShader{"shaders/textVshader.glsl", "shaders/textFshader.glsl"};
	Shader spriteShader{"shaders/quad_vertex.glsl", "shaders/quad_frag.glsl"};
	SpriteRenderer spriteRenderer{};
	TextRenderer textRenderer("fonts/ocraext.ttf");

	Camera camera;
	std::shared_ptr<AudioManager> audio = std::make_shared<AudioManager>();
	Airplane airplane {AirplaneParameters{
		"models/plane/a22.obj",
		"models/air_drop/air_drop.obj",
		"audio/aircraft.wav",
		"audio/parachute.wav",
		audio
	}};
	// in a fjord, with a village ahead and no mountain in the way for a while
	airplane.setPos(glm::vec3(196.0f, 40.0f, -302.0f));
	airplane.setHeading(195.0f);
	airplane.mount(&camera);
	airplane.attach(&window);

	DynamicSystem world(camera, terrainShader, normalShader, airplaneShader, waterShader,
						airplane, REngine::MAX_TERRAIN_HEIGHT, 5.0f);
	world.attach(window.window);
	CloudSystem clouds(camera, cloudShader, glm::vec3(400.0f, 150.0f, 400.0f), 200.0f);

	auto gameParams = std::make_shared<game::GameParameters>(textRenderer, airplane, camera, world, clouds, spriteRenderer);
	gameParams->audio = audio;
	game::Game game(gameParams);
	game.startSailing(); // B changes to the airplane
	game.clock.setHours(REngine::START_HOUR);

	bool showConfig = true;
	float lastTime = 0.0f, smoothTime = 0.0f;
	std::function<void()> drawFrame = [&]{
		const glm::ivec2 size = window.getSize();
		if (size.x == 0 || size.y == 0) return; // minimized
		game.setWindowSize(size);

		const float time = (float)glfwGetTime();
		// loading must not count as flying time
		const float dt = std::min(time - lastTime, 0.1f);
		lastTime = time;
		smoothTime = dt * 0.1f + smoothTime * 0.9f;

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		glViewport(0, 0, size.x, size.y);
		glClearColor(0.1f, 0.1f, 0.1f, 0.1f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		game.update(smoothTime);
		game.draw(textShader, screenShader, spriteShader);
		audio->update();

		if (showConfig){
			ImGui::Begin("Config", &showConfig);
			ImGui::Text("FPS: %f", 1.0f / dt);
			airplane.addConfigParamsToImgui();
			clouds.addConfigParamsToImgui();
			world.addConfigParamsToImgui();
			game.addConfigParamsToImgui();
			ImGui::End();
		}
		ImGui::Render();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		glfwSwapBuffers(window.window);
	};

	// Windows doesn't return from glfwPollEvents while the border is dragged, but it asks for new pictures
	glfwSetWindowUserPointer(window.window, &drawFrame);
	glfwSetWindowRefreshCallback(window.window, [](GLFWwindow* w){
		(*static_cast<std::function<void()>*>(glfwGetWindowUserPointer(w)))();
	});

	bool configKeyDown = false;
	while (!window.shouldClose()){
		if (window.getSize().x == 0) glfwWaitEventsTimeout(0.1);
		drawFrame();
		glfwPollEvents();

		if (glfwGetKey(window.window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
			glfwSetWindowShouldClose(window.window, true);
		const bool pressed = glfwGetKey(window.window, GLFW_KEY_F1) == GLFW_PRESS &&
							 glfwGetKey(window.window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS;
		if (pressed && !configKeyDown) showConfig = !showConfig;
		configKeyDown = pressed;
	}
	glfwSetWindowRefreshCallback(window.window, nullptr);
}

int main() {
	Window window(REngine::WIDTH, REngine::HEIGHT, "Procedural Terrain And Clouds");
	if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
	{
		std::cout << "Failed to initliaze GLAD" << std::endl;
		return -1;
	}
	startImgui(window);
	run(window);
	stopImgui();
	glfwTerminate();
	return 0;
}
