#include "game.h"
#include "mesh.h"
#include "engine_consts.h"


namespace game {


	
	Game::Game(std::shared_ptr<GameParameters> params)
		:params(params), 
		 route([water = params->terrainSystem.waterHeight](glm::vec2 p){ return water - Village::height(p, 6); }, Boat::DRAFT + 0.35f),
		 arrowSprite(params->arrowTexture),
		 circleSprite(params->circleTexture), targetSprite(params->targetTexture), routeSprite(params->targetTexture)
		{
			params->airplane.bindOnDrop(
				std::bind(&Game::onDrop, this)
			);

			/*maybe i should define these in the params too*/
			// glm::mat4 local(1.0f);
			// local = glm::translate(local, glm::vec3(30.0f/2, 30.0f/2, 0.0f));
			// local = glm::rotate(local, glm::radians(180.0f), Z_AXIS);
			// local = glm::translate(local, glm::vec3(-30.0f/2, -30.0f/2, 0.0f));
			// local = glm::scale(local, glm::vec3(30.0f));
			// arrowSprite.setLocalTransform(local);
			arrowSprite.setSize(30.0f);
			//should be set in the way s.t the arrow is pointing to the right
			arrowSprite.setRotation(glm::radians(180.0f));

			// local = glm::scale(glm::mat4(1.0f), glm::vec3(100.0f));
			// circleSprite.setLocalTransform(local);
			circleSprite.setSize(100.0f);

			targetSprite.setSize(10.0f);
			targetSprite.setPulsating(true);
			routeSprite.setSize(3.0f);
		}

	void Game::update(float dt){
		params->terrainSystem.update(dt);

		if (GLFWwindow* window = glfwGetCurrentContext()){
			bool pressed = glfwGetKey(window, GLFW_KEY_N) == GLFW_PRESS;
			if (pressed && !nightKeyDown) clock.skipAhead();
			nightKeyDown = pressed;
			pressed = glfwGetKey(window, GLFW_KEY_B) == GLFW_PRESS;
			if (pressed && !boatKeyDown) switchVehicle();
			boatKeyDown = pressed;
			pressed = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
			if (pressed && !rainKeyDown) weather.toggle();
			rainKeyDown = pressed;
		}
		clock.update(dt);
		updateStart(dt);
		updateSwitching(dt);
		updateWeather(dt);
		playSeaSounds();

		const glm::vec3 player = params->terrainSystem.getPlayerPos();
		glm::vec2 p = {player.x, player.z};
		if (hasTarget && !params->terrainSystem.isSailing() && glm::length2(p - targetCoords) < params->distThresholdSqr && 
			this->dropped)
		{
			hasTarget = false;
			if (params->airplane.isFloating()){ // handed over on the water
				flareStart = player + glm::vec3(0.0f, 1.5f, 0.0f);
				flareTime = 0.0f;
				if (params->audio) params->audio->play2D("audio/bell.wav");
			}
		}
		updateDeliveries(dt);
		if (!hasTarget) findTarget();
		updatePointer();
		updateRoute();

		this->dropped = false;
	}

	void Game::startSailing(){
		starting = true;
		startTime = 0.0f;
		brightness = 0.0f;
		params->terrainSystem.waiting = true;
	}

	void Game::updateStart(float dt){
		if (!starting) return;
		DynamicSystem& world = params->terrainSystem;
		startTime += dt;
		// the villages around are built first. Without any pier it is the airplane
		if (world.villages.busy() && startTime < 20.0f) return;
		if (!world.setSailing(true) && startTime < 3.0f) return;
		starting = world.waiting = false;
		switching = ARRIVING;
		darkTime = 0.0f;
	}

	void Game::updateWeather(float dt){
		DynamicSystem& world = params->terrainSystem;
		const glm::vec3 player = world.getPlayerPos(), view = params->camera.direction;
		weather.update(dt, {player.x, player.z}, {view.x, view.z}, params->cloudSystem.getCloudBottom(),
					   [&world](glm::vec2 p){ return std::max(Village::height(p, 6), world.waterHeight); });

		IAudioManager* audio = params->audio.get();
		Weather::Thunder thunder;
		while (weather.hear(thunder))
			if (audio) audio->playOnce(thunder.close ? "audio/thunder_close.wav" : "audio/thunder_far.wav", thunder.volume, thunder.pitch);
		if (!audio) return;
		if (!rainPlaying && weather.getRain() > 0.0f){
			audio->play2D("audio/rain.wav", true);
			rainPlaying = true;
		}
		// the engine of the airplane is much louder
		if (rainPlaying) audio->setLoop("audio/rain.wav", weather.getRain() * Weather::rainAt(params->camera.position.y, params->cloudSystem.getCloudBottom()) * (world.isSailing() ? 0.5f : 0.3f), 1.0f);
	}

	// horns of the ships, whales and dolphins
	void Game::playSeaSounds(){
		DynamicSystem& world = params->terrainSystem;
		IAudioManager* audio = params->audio.get();
		auto play = [&](const char* file, glm::vec3 from, float volume, float pitch, float reach){
			const float distance = glm::distance(from, params->camera.position) / reach;
			volume *= (world.isSailing() ? 1.0f : 0.4f) / (1.0f + distance * distance);
			if (audio && volume > 0.02f) audio->playOnce(file, volume, pitch);
		};
		Traffic::Horn horn;
		while (world.traffic.hear(horn)) play("audio/horn.wav", horn.position, 0.9f, horn.pitch, 110.0f);
		SeaLife::Sound sound;
		while (world.seaLife.hear(sound)){
			if (sound.kind == SeaLife::Sound::BLOW) play("audio/blow.wav", sound.position, 0.9f * sound.volume, 1.0f, 45.0f);
			else play("audio/splash.wav", sound.position, sound.volume, sound.volume < 0.5f ? 1.7f : 0.8f, 45.0f); // small ones are higher
		}
	}

	void Game::updateDeliveries(float dt){
		DynamicSystem& world = params->terrainSystem;
		if (flareTime >= 0.0f && (flareTime += dt) > 12.0f) flareTime = -1.0f;

		const glm::vec3 boat = world.boat.getPos();
		piers.clear();
		if (world.isSailing()){
			world.villages.findPiers({boat.x, boat.z}, 900.0f, piers);
			GLFWwindow* window = world.window;
			const bool space = window && glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
			const Deliveries::Result r = deliveries.update(dt, world.boat, piers, hasTarget, targetCoords, space);
			if (r.knocks && params->audio) params->audio->play2D("audio/crate.wav");
			// not back to the village where they come from, and only where a boat can go
			if (r.event == Deliveries::LOADED && 
				(!hasTarget || glm::distance(r.village, targetCoords) < 1.0f || !Deliveries::nearest(piers, {boat.x, boat.z}, 900.0f, &targetCoords)))
				hasTarget = false;
			if (r.event == Deliveries::DELIVERED){
				hasTarget = false;
				flareStart = r.position + glm::vec3(0.0f, 1.5f, 0.0f);
				flareTime = 0.0f;
				if (params->audio) params->audio->play2D("audio/bell.wav");
			}
		}
		world.crates.clear();
		deliveries.place(world.boat, piers, world.isSailing(), world.crates);
	}

	void Game::updatePointer(){
		DynamicSystem& world = params->terrainSystem;
		pointer = targetPos;
		if (!world.isSailing()) return;
		// to unload in the village, or to the nearest packages
		const glm::vec2 p(world.boat.getPos().x, world.boat.getPos().z);
		const Deliveries::Pier* pier = Deliveries::nearest(piers, p, 900.0f, deliveries.getCargo() ? &targetCoords : nullptr);
		if (pier) pointer = pier->end;
	}

	void Game::updateRoute(){
		DynamicSystem& world = params->terrainSystem;
		const glm::vec3 player = world.getPlayerPos();
		const glm::vec2 from(player.x, player.z);
		glm::vec2 to(pointer.x, pointer.z);
		if (!world.isSailing()){
			route.fly(from, to);
			return;
		}
		// next to the end of the pier, where the water is deep
		const Deliveries::Pier* pier = Deliveries::nearest(piers, to, 1.0f);
		if (pier) to += pier->out * 5.0f;
		route.sail(from, to);
		// some villages are at another lake
		if (route.hasFailed() && deliveries.getCargo() && !deliveries.isBusy() && hasTarget && unreachable < 12){
			++unreachable;
			hasTarget = false;
		}
		else if (!route.isSearching() && !route.hasFailed()) unreachable = 0;
	}

	// rises quickly, then sinks slowly until it burns out
	void Game::addFlare(Lighting& lighting) const{
		if (flareTime < 0.0f) return;
		const float t = flareTime, up = 1.0f - std::exp(-t * 1.5f);
		lighting.flarePos = flareStart + glm::vec3(3.0f * std::sin(t * 0.6f), 62.0f * up - 1.7f * t, 3.0f * std::sin(t * 0.45f));
		const float flicker = 0.88f + 0.12f * std::sin(t * 31.0f) * std::sin(t * 17.0f);
		lighting.flareColor = glm::vec3(0.16f, 1.0f, 0.30f) * 2.2f * flicker * glm::smoothstep(0.0f, 0.15f, t) * glm::smoothstep(12.0f, 9.0f, t);
	}

	void Game::switchVehicle(){
		if (switching == NOT && !starting) switching = LEAVING;
	}

	void Game::updateSwitching(float dt){
		DynamicSystem& world = params->terrainSystem;
		if (switching == LEAVING){
			brightness = std::max(brightness - dt * 4.0f, 0.0f);
			if (brightness > 0.0f) return;
			world.setSailing(!world.isSailing()); // or it stays, when there is no pier around
			switching = ARRIVING;
			darkTime = 0.0f;
		}
		else if (switching == ARRIVING){
			// the land around the new place may still have to be generated
			darkTime += dt;
			if (darkTime < 0.15f || (darkTime < 1.5f && !world.terrain.isComplete())) return;
			brightness = std::min(brightness + dt * 2.5f, 1.0f);
			if (brightness >= 1.0f) switching = NOT;
		}

		// the boat doesn't have a recording of its own yet, a slow propeller sounds similar
		if (world.isSailing()){
			const float power = std::fabs(world.boat.getEngine());
			params->airplane.setEngineSound(0.25f + 0.35f * power, 0.40f + 0.22f * power);
		}
		else if (starting) params->airplane.setEngineSound(0.0f, 0.4f);
		else if (params->airplane.isFloating() && params->airplane.realistic){
			const float power = std::min(params->airplane.getEngine() * 2.0f, 1.0f);
			params->airplane.setEngineSound(0.3f + 0.7f * power, 0.55f + 0.45f * power);
		}
		else params->airplane.setEngineSound(1.0f, 1.0f);
	}

	void Game::findTarget(){
		const glm::vec3 p = params->terrainSystem.getPlayerPos();
		const unsigned int random = (unsigned int)funcs::genRandomCoords2d(0.0f, 1000000.0f).x;
		hasTarget = params->terrainSystem.villages.findTarget({p.x, p.z}, params->minRange, params->maxRange, random, targetPos,
														params->terrainSystem.isSailing());
		if (hasTarget) targetCoords = {targetPos.x, targetPos.z};
	}

	void Game::draw(Shader &textShader, Shader &screenShader, Shader &spriteShader)
	{        

		Lighting lighting = Lighting::at(clock.getPhase());
		lighting.time = std::fmod((float)glfwGetTime(), 1000.0f);
		// from the boat you look through all of it and not down on it
		lighting.fog = fog * Lighting::mist(clock.getPhase()) * (params->terrainSystem.isSailing() ? 0.55f : 1.0f);
		lighting.fogBottom = params->terrainSystem.waterHeight;
		const bool sailing = params->terrainSystem.isSailing();
		lighting.addAurora(aurora);
		const float height = params->camera.position.y, cloudBottom = params->cloudSystem.getCloudBottom();
		lighting.addStorm(weather.getStorm(), weather.getRain() * Weather::rainAt(height, cloudBottom),
						  Weather::aboveClouds(height, cloudBottom, params->cloudSystem.getCloudTop()));
		lighting.wet = weather.getWetness();
		lighting.flash = weather.getFlash();
		lighting.strikePos = weather.getStrikePos();
		if (sailing) params->terrainSystem.boat.addLights(lighting);
		else params->airplane.addLights(lighting);
		params->terrainSystem.villages.addLights(lighting);
		addFlare(lighting);
		if (hasTarget && showTarget){
			const glm::vec3 p = params->terrainSystem.getPlayerPos();
			const float nearby = sailing ? 14.0f : 70.0f;
			lighting.targetPos = pointer;
			// it is only in the way when the village is already below
			lighting.targetStrength = glm::smoothstep(nearby, nearby * 2.2f, glm::distance(glm::vec2(pointer.x, pointer.z), glm::vec2(p.x, p.z)));
		}
		params->terrainSystem.setLighting(lighting);
		params->cloudSystem.setLighting(lighting);
		if (lighting.flash > 0.0f) params->cloudSystem.setBolt(weather.getBolt());

		params->terrainSystem.draw(fbo);

		// fbo.BindWithoutClear();
		// spriteShader.use();

		const glm::vec3 player = params->terrainSystem.getPlayerPos();
		glm::vec2 airplanePos = glm::vec2(player.x, player.z);

		glm::vec2 diff = (glm::vec2(pointer.x, pointer.z) - airplanePos);
		float dist     = glm::length(diff);
		glm::vec2 dir  = diff / std::max(dist, 0.001f);
		
		// glm::vec3 localVel = params->airplane.getLocalLinVel();
		glm::vec3 currentDir = params->terrainSystem.getPlayerDirection();
		float currentTheta = std::atan2(currentDir.z, currentDir.x);
		// float theta = std::atan2(-dir.y, dir.x);

		// std::cout << glm::degrees(currentTheta) 
		//     << std::endl;

		// // glm::mat4 view = glm::translate(glm::mat4(1.0f), 
		//                     // glm::vec3(0.0f, 0.3f, -1.0f));
		// glm::mat4 view(1.0f);
		// spriteShader.setMatrix("view", view );
		// // spriteShader.setMatrix("view", glm::mat4(1.0f));
		// // // glm::vec3 pos = params->camera.position + params->camera.direction*3.0f 
		// //                 // + params->camera.getUp();
		// glm::vec3 pos = glm::vec3(0.0f, -0.3f, -1.0f);
		// glm::mat4 model(1.0f);
		// model = glm::translate(model, pos);
		// model = glm::rotate(model, theta, glm::vec3(0.0f, 1.0f, 0.0f));
		// spriteShader.setMatrix("model", model);
		// arrowSprite.draw(spriteShader);

		// pos = glm::vec3(0.0f, 0.3f, -1.0f);
		// model = glm::translate(glm::mat4(1.0), pos);
		// model = glm::rotate(model, currentTheta, Y_AXIS);
		// spriteShader.setMatrix("model", model);
		// arrowSprite.draw(spriteShader);
		// fbo.unBind();

		params->cloudSystem.setAirplaneShadow(params->terrainSystem.getShadowTexture(),
											  params->terrainSystem.getShadowMatrix(),
											  params->terrainSystem.getShadowSize(), sailing ? 4.5f : 2.8f, sailing);
		params->cloudSystem.update(fbo);
		screenShader.use();
		screenShader.setFloat("fade", glm::smoothstep(0.0f, 1.0f, brightness));
		params->cloudSystem.draw(screenShader);
		params->terrainSystem.drawRain(fbo.depthTextureId, glm::smoothstep(0.0f, 1.0f, brightness));

		if (brightness < 1.0f) return; // switching between airplane and boat

		glDisable(GL_DEPTH_TEST);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glm::vec2 p = {params->airplane.getPos().x,
					   params->airplane.getPos().z};
		std::ostringstream T;

		T.precision(4);
		T << '(' << p.x << ',' << p.y
		 << ')';
		
		// std::cout << glm::length2(p - targetCoords) << std::endl;
		if (hasTarget && !sailing && glm::length2(p - targetCoords) < params->distThresholdSqr ){
			params->textRenderer.renderText(textShader, 
				/*text*/
				"DROP HERE"
				, 
				/*x, y TO DO: use global params*/
				400.0f, 20.0f,
				/* scale*/
			funcs::remap(std::sin(
				glfwGetTime()*2.0f
			), -1., 1., 0.9, 1.)

			, glm::mix(params->coordsTextColor, glm::vec3(0.62f, 0.74f, 0.90f), lighting.night), 
			TextRenderer::CENTER
			);

			// if (params->airplane.dropped())
			//     targetCoords = funcs::genRandomCoords2d();
		}
		// else
		//     params->textRenderer.renderText(textShader, 
		//         T.str()
		//         , 0.0f, 20.0f,
		//     1.0f
		//     , params->coordsTextColor, 
		//     TextRenderer::TOP_LEFT
		//     );
			

		// std::ostringstream T2;
		// T2 << '(' << targetCoords.x << ',' << targetCoords.y 
		//   << ')';
		// params->textRenderer.renderText(textShader, 
		// 	T2.str(),
		// 	0.0f, 600.0f,
		// 	1.0f, params->tCoordsTextColor, 
		// 	TextRenderer::BOTTOM_LEFT
		// );



		spriteShader.use();
		spriteShader.setFloat("night", lighting.night);
		glm::vec3 pos = glm::vec3(700.0f, 500.0f, 0.0f);
		params->spriteRenderer.draw(circleSprite, spriteShader, pos);

		if (hasTarget){
			for (glm::vec2 dot : route.dots(airplanePos, 50.0f, 440.0f)){
				const glm::vec2 offset = (dot - airplanePos) / 10.0f;
				if (glm::length(offset) > 11.0f) // the arrow is there
					params->spriteRenderer.draw(routeSprite, spriteShader, glm::vec3(glm::vec2(750.0f, 550.0f) + offset, 0.0f),
												0.0f, SpriteRenderer::CENTER);
			}
		}

		pos = glm::vec3(735.0f, 535.0f, 0.0f); 
		params->spriteRenderer.draw(arrowSprite, spriteShader, pos, currentTheta);

		pos = glm::vec3(glm::vec2(750.0f, 550.0f) + dir * std::min(dist/10.0f, 45.0f),
		 0.0f);
		if (hasTarget)
			params->spriteRenderer.draw(targetSprite, spriteShader, pos, 0.0f, 
										SpriteRenderer::CENTER);

	}

	void Game::onDrop(){
		this->dropped = true;
	}

	void Game::addConfigParamsToImgui(){
		float hours = clock.getHours();
		char label[16];
		std::snprintf(label, sizeof(label), "%02d:%02d", (int)hours, (int)(hours * 60.0f) % 60);
		if (ImGui::SliderFloat("Time of Day", &hours, 0.0f, 23.99f, label))
			clock.setHours(hours);
		ImGui::Checkbox("Time Passes", &clock.running);
		if (ImGui::Button(params->terrainSystem.isSailing() ? "Fly (B)" : "Sail (B)")) switchVehicle();
		float rain = weather.wanted;
		if (ImGui::SliderFloat("Rain (R)", &rain, 0.0f, 1.0f)) weather.set(rain);
		ImGui::Checkbox("Weather Changes", &weather.changing);
		ImGui::Checkbox("Lightning", &weather.lightning);
		ImGui::SliderFloat("Fog", &fog, 0.0f, 3.0f);
		ImGui::SliderFloat("Northern Lights", &aurora, 0.0f, 2.0f);
		ImGui::Checkbox("Show Target Village", &showTarget);
		ImGui::SliderFloat("Minutes per Day", &clock.minutesPerDay, 1.0f, 60.0f);
		// ImGui::ColorEdit3("Text Color", &params->coordsTextColor[0]);
		// ImGui::ColorEdit3("Target Text Color", &params->tCoordsTextColor[0]);
	}

	Game::~Game(){
	}

}