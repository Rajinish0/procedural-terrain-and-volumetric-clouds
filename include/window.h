#ifndef  WINDOW_HEADER
#define WINDOW_HEADER
#include <iostream>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

struct Window {
	GLFWwindow* window;

	Window(int w, int h, const char *name = "opengl") {
		glfwInit();
		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
		glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

		glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

		window = glfwCreateWindow(w, h, name, NULL, NULL);
		if (window == NULL) {
			std::cerr << "Failed to create window" << std::endl;
			glfwTerminate();
		}

		glfwSetWindowSizeLimits(window, 480, 360, GLFW_DONT_CARE, GLFW_DONT_CARE);
		glfwMakeContextCurrent(window);
	}

	// in pixels, 0 while it is minimized
	glm::ivec2 getSize() const {
		glm::ivec2 size(0);
		glfwGetFramebufferSize(window, &size.x, &size.y);
		return size;
	}

	bool shouldClose() {
		return glfwWindowShouldClose(window);
	}

	void update() {
		glfwSwapBuffers(window);
		glfwPollEvents();
	}

};

#endif // ! WINDOW_HEADER