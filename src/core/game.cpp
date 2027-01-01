#include "game.h"
#include "mesh.h"
#include "engine_consts.h"


namespace game {


	
	Game::Game(std::shared_ptr<GameParameters> params)
		:params(params), 
		 route([water = params->terrainSystem.waterHeight](glm::vec2 p){ return water - Village::height(p, 6); }, Boat::DRAFT + 0.35f),
		 map(params->terrainSystem.waterHeight)
		{
			params->airplane.bindOnDrop(
				std::bind(&Game::onDrop, this)
			);
			createMenu();
		}

	void Game::update(float dt){
		if (GLFWwindow* window = glfwGetCurrentContext()) menu.readInput(window, dt);
		if (params->audio){
			params->audio->setVolume(volume * volume); // so it sounds evenly spread over the slider
			params->audio->setPaused(menu.isOpen() && menu.getPage() != "Sound");
		}
		if (menu.isOpen()) return updatePaused(dt);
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
			pressed = glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS;
			if (pressed && !winterKeyDown) weather.toggleWinter();
			winterKeyDown = pressed;
			DynamicSystem& world = params->terrainSystem;
			pressed = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
			if (pressed && !climbKeyDown && switching == NOT) world.climb();
			climbKeyDown = pressed;
			pressed = glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS;
			if (pressed && !gunKeyDown && switching == NOT) world.switchGun();
			gunKeyDown = pressed;
			pressed = glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS;
			if (pressed && !whistleKeyDown && world.whistle() && params->audio) params->audio->playOnce("audio/call.wav", 0.55f, 1.0f, 0.38f);
			whistleKeyDown = pressed;
			pressed = glfwGetKey(window, GLFW_KEY_P) == GLFW_PRESS;
			if (pressed && !petKeyDown && switching == NOT) world.pet();
			petKeyDown = pressed;
			if (glfwGetKey(window, GLFW_KEY_G) == GLFW_PRESS) world.greet();
		}
		clock.update(dt);
		updateStart(dt);
		updateSwitching(dt);
		updateWeather(dt);
		sinceCrash += dt;
		sinceBang += dt;
		playSeaSounds();
		playGunSounds();
		updateStory();

		const glm::vec3 player = params->terrainSystem.getPlayerPos();
		glm::vec2 p = {player.x, player.z};
		if (hasTarget && params->terrainSystem.isFlying() && glm::length2(p - targetCoords) < params->distThresholdSqr && 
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
		if (showMap) map.update(p);
		mapReach += (reachOfMap() - mapReach) * (1.0f - std::exp(-2.5f * dt));

		this->dropped = false;
	}

	// only what he can change in the menu
	void Game::updatePaused(float dt){
		params->terrainSystem.updatePaused(dt);
		updateWeather(dt);
		playRaceSounds();
	}

	void Game::load(const std::string& file){
		saveFile = file;
		Savegame game;
		if (game.read(file)) params->terrainSystem.herds.settle(game.herds);
	}

	void Game::save() const{
		Savegame game;
		game.herds = params->terrainSystem.herds.getSettled();
		if (!saveFile.empty() && !game.write(saveFile)) std::cerr << "Can't write " << saveFile << std::endl;
	}

	// a herd is at home now
	void Game::updateStory(){
		if (!params->terrainSystem.herds.cameHome()) return;
		if (params->audio) params->audio->playOnce("audio/bell.wav", 0.5f, 0.8f);
		save();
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
		if (!world.setVehicle(DynamicSystem::BOAT) && startTime < 3.0f) return;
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
		// The engine of the airplane is much louder. And snow makes no sound
		playLoop("audio/rain.wav", weather.getRain() * (1.0f - Lighting::freezing(weather.winter)) * Weather::rainAt(params->camera.position.y, params->cloudSystem.getCloudBottom())
								   * (world.isFlying() ? 0.3f : 0.5f), 1.0f);
	}

	// starts when it can be heard for the first time
	void Game::playLoop(const std::string& file, float volume, float pitch){
		if (!params->audio) return;
		if (loops.count(file) == 0){
			if (volume <= 0.0f) return;
			params->audio->play2D(file, true);
			loops.insert(file);
		}
		params->audio->setLoop(file, volume, pitch);
	}

	// horns of the ships, whales and dolphins
	void Game::playSeaSounds(){
		DynamicSystem& world = params->terrainSystem;
		IAudioManager* audio = params->audio.get();
		auto play = [&](const char* file, glm::vec3 from, float volume, float pitch, float reach, float delay = 0.0f){
			const float distance = glm::distance(from, params->camera.position) / reach;
			volume *= (world.isFlying() ? 0.4f : 1.0f) / (1.0f + distance * distance);
			if (audio && volume > 0.02f) audio->playOnce(file, volume, pitch, delay);
		};
		// the floats of the airplane, all the time while they glide over the water
		const float rushing = world.isFlying() && !starting ? params->airplane.floats.getRushing() * brightness : 0.0f;
		playLoop("audio/glide.wav", 0.9f * rushing, 0.75f + 0.40f * rushing);

		Traffic::Horn horn;
		while (world.traffic.hear(horn)) play("audio/horn.wav", horn.position, 0.9f, horn.pitch, 110.0f);
		// The nearest train: the wheels are only a quiet rumble, the locomotive puffs in the rhythm of its rods
		const Railway::Noise train = world.railway.listen(params->camera.position);
		playLoop("audio/train.wav", (world.isFlying() ? 0.20f : 0.40f) * train.volume * std::sqrt(train.speed) * (starting ? 0.0f : brightness), 0.72f + 0.30f * train.speed);
		Railway::Sound steam;
		while (world.railway.hear(steam)){
			const float vary = (float)std::rand() / RAND_MAX;
			static int chuff = 0;
			if (steam.kind == Railway::Sound::WHISTLE) play("audio/whistle.wav", steam.position, 0.55f, 1.0f, 120.0f);
			else if (steam.kind == Railway::Sound::STEAM) play("audio/steam.wav", steam.position, 0.40f, 0.95f + 0.1f * vary, 28.0f);
			else play(("audio/chuff" + std::to_string(1 + (chuff++ & 3)) + ".wav").c_str(), steam.position, 0.55f * steam.volume, 0.95f + 0.08f * vary, 40.0f, std::max(0.06f - steam.ago, 0.001f));
		}
		DynamicSystem::HoofSound hoof;
		while (world.hear(hoof)){
			if (hoof.boot){
				static const char* grounds[] = {"step_soft", "step_hard", "hoof_water", "step_snow"};
				static const int kinds[] = {7, 6, 6, 6};
				static int before = 0;
				const int n = kinds[hoof.ground];
				before = (before + 1 + std::rand() % (n - 1)) % n;
				const bool water = hoof.ground == DynamicSystem::HoofSound::WATER;
				play(("audio/" + std::string(grounds[hoof.ground]) + std::to_string(before + 1) + ".wav").c_str(), hoof.position,
					 (water ? 0.22f : 0.30f) + 0.28f * hoof.volume, (water ? 1.18f : 0.94f) + 0.12f * (float)std::rand() / RAND_MAX, 9.0f);
				continue;
			}
			// many recordings for every ground, never the same one twice in a row
			static const char* names[] = {"soft", "hard", "water"};
			static const int counts[] = {8, 8, 6};
			static int last = 0;
			const int count = counts[hoof.ground];
			last = (last + 1 + std::rand() % (count - 1)) % count;
			const std::string file = std::string("audio/hoof_") + names[hoof.ground] + std::to_string(last + 1) + ".wav";
			const float pitch = (hoof.ground == DynamicSystem::HoofSound::WATER ? 0.92f : 0.94f) + 0.12f * (float)std::rand() / RAND_MAX;
			// All of them come a little later than they are seen, but exactly in the rhythm of the legs and not in the one of the pictures
			const float delay = std::max(0.06f - hoof.ago, 0.001f);
			play(file.c_str(), hoof.position, (hoof.saddle ? 1.0f : 0.6f) * (0.18f + 0.47f * hoof.volume), pitch, 14.0f, delay);
			// the leather of the saddle
			static int quiet = 0;
			if (hoof.saddle && --quiet < 0){
				quiet = 2 + std::rand() % 5;
				play(("audio/saddle" + std::to_string(1 + std::rand() % 5) + ".wav").c_str(), hoof.position, 0.10f + 0.08f * hoof.volume, 0.9f + 0.2f * (float)std::rand() / RAND_MAX, 14.0f, delay + 0.05f);
			}
		}
		playRaceSounds();
		SeaLife::Sound sound;
		while (world.seaLife.hear(sound)){
			if (sound.kind == SeaLife::Sound::BLOW) play("audio/blow.wav", sound.position, 0.9f * sound.volume, 1.0f, 45.0f);
			else play("audio/splash.wav", sound.position, sound.volume, sound.volume < 0.5f ? 1.7f : 0.8f, 45.0f); // small ones are higher
		}
	}

	// the revolver, and what it hits
	void Game::playGunSounds(){
		DynamicSystem& world = params->terrainSystem;
		IAudioManager* audio = params->audio.get();
		// never the same recording two times in a row
		auto play = [&](const std::string& name, int count, glm::vec3 from, float volume, float reach, float vary, float delay = 0.0f, float pitch = 1.0f){
			static int before = 0;
			before = count > 1 ? (before + 1 + std::rand() % (count - 1)) % count : 0;
			const float far = glm::distance(from, params->camera.position) / reach;
			volume /= 1.0f + far * far;
			if (audio && volume > 0.02f) audio->playOnce("audio/" + name + (count > 1 ? std::to_string(before + 1) : "") + ".wav", volume, pitch + vary * (2.0f * (float)std::rand() / RAND_MAX - 1.0f), delay);
		};
		DynamicSystem::GunSound gun;
		while (world.hear(gun)){
			using S = DynamicSystem::GunSound;
			// what is further away is heard a moment later
			const float late = glm::distance(gun.position, params->camera.position) / 340.0f;
			if (gun.kind == S::SHOT) play("shot", 3, gun.position, 0.62f, 60.0f, 0.03f);
			else if (gun.kind == S::LOAD) play("gun_load", 1, gun.position, 0.55f, 8.0f, 0.02f, 0.1f);
			else if (gun.kind == S::TAKE) play("gun_draw", 1, gun.position, 0.45f, 8.0f, 0.03f);
			else if (gun.kind == S::EARTH) play("shot_earth", 1, gun.position, 0.40f, 14.0f, 0.12f, late);
			else if (gun.kind == S::STONE) play("shot_stone", 1, gun.position, 0.45f, 22.0f, 0.10f, late);
			else if (gun.kind == S::WOOD) play("shot_wood", 2, gun.position, 0.50f, 18.0f, 0.10f, late);
			else play("hoof_water", 6, gun.position, 0.50f, 18.0f, 0.15f, late);
		}
		Targets::Sound sound;
		while (world.targets.hear(sound)){
			using S = Targets::Sound;
			const float late = glm::distance(sound.position, params->camera.position) / 340.0f;
			if (sound.kind == S::GLASS) play("glass", 4, sound.position, 0.80f, 24.0f, 0.07f, late);
			else if (sound.kind == S::SHARDS) play("shards", 2, sound.position, 0.35f * sound.volume, 14.0f, 0.10f, late);
			else if (sound.kind == S::CAN) play("can", 3, sound.position, 0.85f, 24.0f, 0.08f, late);
			else if (sound.kind == S::CAN_FALLS) play("can_drop", 2, sound.position, 0.12f + 0.35f * sound.volume, 14.0f, 0.12f, late);
			else if (sound.kind == S::PLATE) play("shot_wood", 2, sound.position, 0.75f, 30.0f, 0.08f, late);
			else if (sound.kind == S::FALLS) play("shot_wood", 2, sound.position, 0.50f * sound.volume, 24.0f, 0.06f, late, 0.55f);
			else if (sound.kind == S::START) play("bell", 1, sound.position, 0.30f, 50.0f, 0.0f, 0.15f, 1.6f);
			else if (sound.kind == S::LOST) play("shot_wood", 2, sound.position, 0.45f, 30.0f, 0.04f, late, 0.45f);
			else {
				play("bell", 1, sound.position, 0.9f, 70.0f, 0.0f, 0.25f);
				// from behind the range, so that he sees it without looking up
				const glm::vec3 way = sound.position - params->camera.position;
				flareStart = sound.position + 85.0f * glm::normalize(glm::vec3(way.x, 0.0f, way.z) + 1e-4f);
				flareTime = 0.0f;
			}
		}
	}

	// the engine of the buggy, the nearest one of the others, and the gate
	void Game::playRaceSounds(){
		DynamicSystem& world = params->terrainSystem;
		IAudioManager* audio = params->audio.get();
		const float loud = starting ? 0.0f : brightness;
		Buggy& own = world.buggy;
		auto pitchOf = [](const Buggy& car){ return 0.70f + 1.15f * car.getRevs(); };
		// two recordings of it: one without load, and one that roars while he is on the gas
		const float engine = world.isDriving() ? loud * engineVolume * (0.20f + 0.16f * own.getRevs()) : 0.0f, load = glm::smoothstep(0.0f, 0.9f, own.getGas());
		playLoop("audio/buggy.wav", engine * std::sqrt(1.0f - 0.85f * load), pitchOf(own));
		playLoop("audio/buggy_load.wav", engine * 1.25f * std::sqrt(load), pitchOf(own));

		const Buggy* nearest = nullptr;
		float distance = 160.0f;
		if (world.race.enabled && world.race.getCircuit()) for (const Race::Driver& d : world.race.getDrivers()){
			const float far = glm::distance(d.car.getPos(), params->camera.position);
			if (d.car.isPlaced() && far < distance){ distance = far; nearest = &d.car; }
		}
		float volume = 0.0f, pitch = 1.0f;
		if (nearest){
			volume = loud * engineVolume * (world.isFlying() ? 0.3f : 1.0f) * (0.13f + 0.15f * nearest->getRevs()) * glm::smoothstep(160.0f, 90.0f, distance) / (1.0f + distance * distance / (16.0f * 16.0f));
			// higher while it comes closer
			const glm::vec3 to = (params->camera.position - nearest->getPos()) / std::max(distance, 1.0f);
			pitch = pitchOf(*nearest) * 0.96f * (1.0f + glm::clamp(glm::dot(nearest->getVelocity() - (world.isDriving() ? own.getVelocity() : glm::vec3(0.0f)), to) / 340.0f, -0.1f, 0.1f));
		}
		playLoop("audio/buggy_far.wav", volume, pitch);

		auto play = [&](const char* file, glm::vec3 from, float volume, float pitch, float reach){
			const float far = glm::distance(from, params->camera.position) / reach;
			volume *= loud * (world.isFlying() ? 0.4f : 1.0f) / (1.0f + far * far);
			if (audio && volume > 0.02f) audio->playOnce(file, volume, pitch);
		};
		const float vary = (float)std::rand() / RAND_MAX;
		// one hit isn't heard twice, and never the same recording two times in a row. hard: 0..1
		auto hit = [&](bool wood, glm::vec3 p, float hard){
			if (sinceCrash < 0.16f) return;
			sinceCrash = 0.0f;
			static int before = 0;
			before = (before + 1 + std::rand() % 2) % 3;
			const std::string file = !wood && hard > 0.75f ? "audio/crash_hard.wav" : (wood ? "audio/crash_wood" : "audio/crash") + std::to_string(before + 1) + ".wav";
			play(file.c_str(), p, 0.20f + 0.60f * hard, 0.90f + 0.18f * vary, 24.0f);
		};
		const float crash = own.takeCrash(), thump = own.takeThump(), bang = own.takeBang();
		if (crash > 2.0f) hit(!world.isAtRock(own.getPos()), own.getPos(), std::min(crash / 11.0f, 1.0f));
		else if (thump > 2.5f) hit(true, own.getPos(), std::min(thump / 16.0f, 0.6f));
		const float bump = params->airplane.floats.takeBump();
		if (bump > 2.5f && world.isFlying()) hit(true, world.getPlayerPos(), std::min(bump / 20.0f, 0.8f));
		auto pop = [&](glm::vec3 p, float strength, float volume){
			play(("audio/bang" + std::to_string(1 + std::rand() % 3) + ".wav").c_str(), p, engineVolume * volume * (0.5f + 0.5f * strength), 0.88f + 0.28f * vary, 26.0f);
		};
		if (bang > 0.0f && world.isDriving()) pop(own.getExhaust(), bang, 0.42f);
		Race::Sound s;
		while (world.race.hear(s)){
			if (s.kind == Race::Sound::LAMP) play("audio/bell.wav", s.position, 0.35f, 1.5f, 60.0f);
			else if (s.kind == Race::Sound::GO) play("audio/bell.wav", s.position, 0.65f, 2.2f, 60.0f);
			else if (s.kind == Race::Sound::LAP) play("audio/bell.wav", s.position, 0.35f, 1.5f, 60.0f);
			else if (s.kind == Race::Sound::CRASH || s.kind == Race::Sound::TREE) hit(s.kind == Race::Sound::TREE, s.position, s.volume);
			else if (s.kind == Race::Sound::BANG){
				if (sinceBang < 0.10f) continue;
				sinceBang = 0.0f;
				pop(s.position, s.volume, 0.30f);
			}
			else {
				play("audio/bell.wav", s.position, 0.9f, 1.0f, 60.0f);
				flareStart = s.position + glm::vec3(0.0f, 2.0f, 0.0f);
				flareTime = 0.0f;
			}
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

	// first the boat, then the horse, the buggy and the airplane
	DynamicSystem::Vehicle Game::nextVehicle(int steps) const{
		static const DynamicSystem::Vehicle order[] = {DynamicSystem::BOAT, DynamicSystem::HORSE, DynamicSystem::BUGGY, DynamicSystem::AIRPLANE};
		int now = 0;
		while (order[now] != params->terrainSystem.getVehicle()) ++now;
		return order[(now + steps) % DynamicSystem::VEHICLES];
	}

	void Game::switchVehicle(){
		if (switching == NOT && !starting) switching = LEAVING;
	}

	void Game::updateSwitching(float dt){
		DynamicSystem& world = params->terrainSystem;
		if (switching == LEAVING){
			brightness = std::max(brightness - dt * 4.0f, 0.0f);
			if (brightness > 0.0f) return;
			// Or it takes the next one, when there is no pier or no land around
			if (wantedVehicle != DynamicSystem::VEHICLES) world.setVehicle(wantedVehicle);
			else for (int i = 1; i < DynamicSystem::VEHICLES; ++i)
				if (world.setVehicle(nextVehicle(i))) break;
			wantedVehicle = DynamicSystem::VEHICLES;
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

		if (starting || world.isRiding() || world.isDriving()) params->airplane.setEngineSound(0.0f, 0.4f);
		else if (world.isSailing()){ // a slow propeller sounds similar to the engine of a boat
			const float power = std::fabs(world.boat.getEngine());
			params->airplane.setEngineSound(0.25f + 0.35f * power, 0.40f + 0.22f * power);
		}
		else if (params->airplane.isFloating() && params->airplane.flight.realistic){
			const float power = std::min(params->airplane.flight.getEngine() * 2.0f, 1.0f);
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

	void Game::draw(Shader &textShader, Shader &screenShader)
	{        

		Lighting lighting = Lighting::at(clock.getPhase(), weather.winter);
		lighting.time = std::fmod((float)glfwGetTime(), 1000.0f);
		// from the boat you look through all of it and not down on it
		lighting.fog = fog * Lighting::mist(clock.getPhase()) * (params->terrainSystem.isFlying() ? 1.0f : 0.55f);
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
		else if (params->terrainSystem.isFlying()) params->airplane.addLights(lighting);
		else if (params->terrainSystem.isDriving()) params->terrainSystem.buggy.addLights(lighting);
		params->terrainSystem.villages.addLights(lighting);
		if (lighting.night > 0.3f) params->terrainSystem.targets.findLights(params->camera.position, lighting.lanterns, Lighting::LANTERNS);
		addFlare(lighting);
		if (hasTarget && showTarget && !params->terrainSystem.isRiding() && !params->terrainSystem.isDriving()){
			const glm::vec3 p = params->terrainSystem.getPlayerPos();
			const float nearby = sailing ? 14.0f : 70.0f;
			lighting.targetPos = pointer;
			// it is only in the way when the village is already below
			lighting.targetStrength = glm::smoothstep(nearby, nearby * 2.2f, glm::distance(glm::vec2(pointer.x, pointer.z), glm::vec2(p.x, p.z)));
		}
		params->cloudSystem.addMountainShade(lighting);
		params->terrainSystem.setLighting(lighting);
		params->cloudSystem.setLighting(lighting);
		if (lighting.flash > 0.0f) params->cloudSystem.setBolt(weather.getBolt());

		const glm::ivec2 scene = glm::max(glm::ivec2(glm::vec2(windowSize) * resolution + 0.5f), glm::ivec2(16));
		fbo.resize(scene.x, scene.y);
		params->terrainSystem.draw(fbo);
		params->cloudSystem.setVehicleShadow(params->terrainSystem.getShadow());
		params->cloudSystem.setCrowdShadow(params->terrainSystem.getCrowdShadow());
		params->cloudSystem.update(fbo);

		// the scene can have fewer pixels than the window
		glViewport(0, 0, windowSize.x, windowSize.y);
		screenShader.use();
		screenShader.setFloat("fade", smoothBrightness());
		params->cloudSystem.draw(screenShader);
		params->terrainSystem.drawRain(fbo.depthTextureId, smoothBrightness());

		if (brightness >= 1.0f) drawHud(textShader, lighting.night); // not while switching between airplane and boat
	}

	void Game::drawHud(Shader &textShader, float night){
		glDisable(GL_DEPTH_TEST);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		// It is always 600 units high, so it grows with the window
		const float height = 600.0f, width = height * (float)windowSize.x / (float)windowSize.y;
		const glm::mat4 proj = glm::ortho(0.0f, width, height, 0.0f, -1.0f, 1.0f);
		textShader.use();
		textShader.setMatrix("proj", proj);

		const glm::vec3 pos = params->terrainSystem.getPlayerPos();
		const glm::vec2 player(pos.x, pos.z);
		if (hasTarget && params->terrainSystem.isFlying() && glm::length2(player - targetCoords) < params->distThresholdSqr)
			params->textRenderer.renderText(textShader, "DROP HERE", width * 0.5f, 20.0f,
				funcs::remap(std::sin(glfwGetTime()*2.0f), -1., 1., 0.9, 1.),
				glm::mix(params->coordsTextColor, glm::vec3(0.62f, 0.74f, 0.90f), night), TextRenderer::CENTER);

		drawAimDot(width, height);
		// at the bottom on the right
		if (showMap) drawMap(proj, glm::vec2(width, height) - (MiniMap::RADIUS + 16.0f), night);
		menu.draw(windowSize);
	}

	void Game::drawAimDot(float width, float height){
		const float strength = params->terrainSystem.getAimDot();
		if (strength < 0.01f) return;
		if (!dotShader){
			dotShader = std::make_unique<Shader>("shaders/dot_v.glsl", "shaders/dot_f.glsl");
			glGenVertexArrays(1, &dotVAO);
		}
		const float radius = 3.4f; // with its edge
		dotShader->use();
		dotShader->setVec2("size", {2.0f * radius / width, 2.0f * radius / height});
		dotShader->setFloat("strength", strength);
		glBindVertexArray(dotVAO);
		glDrawArrays(GL_TRIANGLES, 0, 6);
		glBindVertexArray(0);
	}

	// the faster you are, the further you have to see
	float Game::reachOfMap() const{
		const DynamicSystem& world = params->terrainSystem;
		if (world.isDriving()) return world.race.getState() == Race::RACING ? 400.0f : 300.0f;
		return world.isFlying() ? 620.0f : world.isSailing() ? 360.0f : 240.0f;
	}

	void Game::drawMap(const glm::mat4& proj, glm::vec2 middle, float night){
		DynamicSystem& world = params->terrainSystem;
		auto flat = [](glm::vec3 v){ return glm::vec2(v.x, v.z); };
		const glm::vec2 player = flat(world.getPlayerPos());
		map.begin(player, flat(params->camera.direction), mapReach);

		// --- the rails, pale where they are in a tunnel
		if (world.railway.enabled) world.railway.forEachStretch([&](const Stretch& s){
			if (glm::distance(player, glm::clamp(player, s.lo, s.hi)) > mapReach) return;
			const size_t step = 6;
			for (size_t i = 0; i + 1 < s.points.size(); i += step){
				const Stretch::Point &a = s.points[i], &b = s.points[std::min(i + step, s.points.size() - 1)];
				if (map.isOn(flat(a.position), 20.0f)) map.line(flat(a.position), flat(b.position), 1.3f, {0.20f, 0.17f, 0.16f, a.kind == Stretch::TUNNEL ? 0.25f : 0.9f});
			}
		});

		// --- the villages
		const glm::ivec2 first(glm::floor((player - mapReach) / Village::CELL)), last(glm::floor((player + mapReach) / Village::CELL));
		if (world.villages.enabled) for (int y = first.y; y <= last.y; ++y) for (int x = first.x; x <= last.x; ++x){
			const Village* v = world.villages.find({x, y});
			if (!v || !v->exists) continue;
			for (int type : {Village::PIER, Village::HOUSE, Village::TOWER, Village::LIGHTHOUSE}) for (const Village::Building& b : v->buildings[type]){
				const glm::vec2 p = flat(b.position), front(std::sin(b.yaw), std::cos(b.yaw));
				if (type == Village::PIER) map.box(p + front * 0.5f * b.size.z, front, b.size.z, b.size.x, {0.36f, 0.27f, 0.20f, 1.0f}, 1.2f);
				else if (type == Village::LIGHTHOUSE){ map.dot(p, 2.6f, {0.75f, 0.16f, 0.12f, 1.0f}); map.dot(p, 1.4f, glm::vec4(1.0f)); }
				else map.box(p, front, b.size.z, b.size.x, type == Village::TOWER ? glm::vec4(0.95f, 0.93f, 0.88f, 1.0f) : glm::vec4(0.55f, 0.20f, 0.15f, 1.0f), 1.35f);
			}
		}

		// --- the fences with the bottles
		for (const auto& s : world.targets.getStands()) {
			map.line(flat(s->middle) - s->along * 5.0f, flat(s->middle) + s->along * 5.0f, 1.3f, {0.93f, 0.88f, 0.74f, 1.0f});
			for (const auto& p : s->plates) map.dot(flat(p.foot), 1.1f, {0.93f, 0.88f, 0.74f, 1.0f});
		}

		// --- the pasture and the cabin
		const Homestead& homestead = world.homestead;
		if (homestead.enabled && map.isOn(Homestead::MEADOW, 60.0f)){
			const std::vector<glm::vec2>& fence = Homestead::fence();
			for (size_t i = 0; i + 1 < fence.size(); ++i) map.line(fence[i], fence[i + 1], 0.8f, {0.93f, 0.88f, 0.74f, 1.0f});
			map.box(Homestead::CABIN, {0.80f, 0.60f}, 5.0f, 6.0f, {0.24f, 0.14f, 0.08f, 1.0f}, 1.35f);
		}

		// --- the race tracks, and the others who race there
		if (world.race.enabled) world.race.forEachCircuit([&](const Circuit& c){
			if (glm::distance(player, glm::clamp(player, c.lo, c.hi)) > mapReach) return;
			const size_t step = 3, n = c.points.size();
			for (int pass = 0; pass < 2; ++pass) for (size_t i = 0; i < n; i += step){
				const glm::vec2 a = flat(c.points[i].position), b = flat(c.points[i + step < n ? i + step : 0].position);
				if (map.isOn(a, 20.0f)) map.line(a, b, pass ? 1.7f : 2.9f, pass ? glm::vec4(0.80f, 0.62f, 0.40f, 1.0f) : glm::vec4(0.25f, 0.16f, 0.09f, 1.0f));
			}
		});
		if (world.race.enabled && world.race.getCircuit()) for (const Race::Driver& d : world.race.getDrivers()){
			map.dot(flat(d.car.getPos()), 2.7f, {0.97f, 0.95f, 0.90f, 1.0f});
			map.dot(flat(d.car.getPos()), 1.9f, glm::vec4(glm::sqrt(d.paint), 1.0f));
		}

		// --- who is on the way there
		if (world.traffic.enabled) for (const Traffic::Ship& s : world.traffic.getShips())
			map.box(s.position, s.bow(), s.length(), s.width(), {0.97f, 0.97f, 0.95f, 1.0f}, 2.0f);
		if (world.railway.enabled) for (const Railway::Train& t : world.railway.getTrains()) for (int i = Railway::CARS - 1; i >= 0; --i)
			if (t.cars[i].visible) map.box(flat(t.cars[i].position), flat(t.cars[i].forwards), 15.0f, 5.0f, i ? glm::vec4(0.45f, 0.13f, 0.11f, 1.0f) : glm::vec4(0.05f, 0.05f, 0.06f, 1.0f), 2.6f);

		// on land you just ride around
		const bool hasTarget = this->hasTarget && !world.isRiding() && !world.isDriving();
		if (hasTarget) for (glm::vec2 dot : route.dots(player, world.isFlying() ? 45.0f : 26.0f, mapReach))
			if (glm::length(map.toMap(dot)) > 9.0f) map.dot(dot, 1.3f, {1.0f, 0.86f, 0.42f, 1.0f}); // the arrow is there

		// --- on top of the edge
		map.edge();
		const glm::vec3 paper(0.95f, 0.92f, 0.84f), ink(0.16f, 0.12f, 0.10f), brown(0.45f, 0.28f, 0.16f), gold(0.95f, 0.72f, 0.25f);
		// his own ones only when he could lose them, otherwise they cover the arrow
		auto isApart = [&](glm::vec3 p){ return glm::length(map.toMap(flat(p))) > 15.0f; };
		if (world.boat.isPlaced() && !world.isSailing() && isApart(world.boat.getPos())) map.badge(flat(world.boat.getPos()), MiniMap::SHIP, paper, ink, false);
		if (homestead.enabled){
			if (isApart({Homestead::WRECK.x, 0.0f, Homestead::WRECK.y})) map.badge(Homestead::WRECK, MiniMap::WRECK, glm::vec3(0.62f, 0.60f, 0.55f), ink, false);
			// he has to know the way when he leads a herd
			if (isApart({Homestead::MEADOW.x, 0.0f, Homestead::MEADOW.y})) map.badge(Homestead::MEADOW, MiniMap::HOUSE, paper, ink, world.herds.isFollowed());
		}
		// the nearest race track, and the way back to it when he got lost
		if (world.race.enabled && world.race.getCircuit() && !world.isSailing() && !world.isFlying()){
			const glm::vec2 start = flat(world.race.getCircuit()->points[0].position);
			if (isApart({start.x, 0.0f, start.y})) map.badge(start, MiniMap::FLAG, paper, ink, world.isDriving() && world.race.getState() != Race::RACING);
		}
		// the wild horses, or at least the direction to the nearest ones
		std::vector<Herds::Sight> herds = world.herds.findAround(player, 1200.0f);
		std::sort(herds.begin(), herds.end(), [&](const Herds::Sight& a, const Herds::Sight& b){ return glm::distance(a.position, player) > glm::distance(b.position, player); });
		for (const Herds::Sight& h : herds) map.badge(h.position, MiniMap::HORSE_HEAD, h.tame ? gold : brown, h.tame ? ink : paper, &h == &herds.back());
		if (world.isOnFoot() && isApart(world.horse.getPos())) map.badge(flat(world.horse.getPos()), MiniMap::HORSE_HEAD, paper, ink, true);
		glm::vec2 back;
		if (world.isDriving() && world.race.findWayBack(back)) map.target(back, 4.2f + 0.8f * std::sin((float)glfwGetTime() * 3.0f));
		if (hasTarget) map.target(flat(pointer), 4.2f + 0.8f * std::sin((float)glfwGetTime() * 3.0f));
		map.player(flat(world.getPlayerDirection()));

		map.draw(proj, middle, 600.0f / (float)windowSize.y, night, Lighting::freezing(weather.winter));
	}

	void Game::setWindowSize(glm::ivec2 size){
		if (size == windowSize) return;
		windowSize = size;
		params->camera.setSize(size.x, size.y);
		// the clouds take the most time, and they need more for every pixel
		resolution = std::min(std::sqrt(MAX_PIXELS / (float)(size.x * size.y)), 1.0f);
	}

	void Game::onDrop(){
		this->dropped = true;
	}

	void Game::createMenu(){
		DynamicSystem& world = params->terrainSystem;
		auto number = [](const char* format){ return [format](float v){ char text[32]; std::snprintf(text, sizeof(text), format, v); return std::string(text); }; };

		Menu::Page& travel = menu.page("Travel");
		const struct{ const char* name; DynamicSystem::Vehicle vehicle; } ways[] = {{"Boat", DynamicSystem::BOAT}, {"Horse", DynamicSystem::HORSE}, {"Buggy", DynamicSystem::BUGGY}, {"Airplane", DynamicSystem::AIRPLANE}};
		for (const auto& w : ways) travel.button(w.name, [this, v = w.vehicle]{
			menu.show(false);
			if (params->terrainSystem.getVehicle() == v || switching != NOT || starting) return;
			wantedVehicle = v;
			switchVehicle();
		}, [&world, v = w.vehicle]{ return world.getVehicle() == v; });
		travel.button("Let the horses at home go", [this]{ params->terrainSystem.herds.release(); save(); });
		travel.onlyWhen([&world]{ return !world.herds.getSettled().empty(); });

		Menu::Page& sky = menu.page("Weather");
		sky.slider("Time of day", 0.0f, 23.99f, [this]{ return clock.getHours(); }, [this](float v){ clock.setHours(v); }, [](float v){
			char text[16];
			std::snprintf(text, sizeof(text), "%02d:%02d", (int)v, (int)(v * 60.0f) % 60);
			return std::string(text);
		});
		sky.toggle("Time passes", &clock.running);
		sky.slider("Minutes per day", &clock.minutesPerDay, 1.0f, 60.0f, 0);
		sky.slider("Rain or snow", 0.0f, 1.0f, [this]{ return weather.wanted; }, [this](float v){ weather.set(v); }, number("%.2f"));
		sky.slider("Winter", 0.0f, 1.0f, [this]{ return weather.winter; }, [this](float v){ weather.setWinter(v); }, number("%.2f"));
		sky.toggle("Weather changes", &weather.changing);
		sky.toggle("Lightning", &weather.lightning);
		sky.slider("Fog", &fog, 0.0f, 3.0f, 1);
		sky.slider("Northern lights", &aurora, 0.0f, 2.0f, 1);

		menu.page("World"); // the pages stay in this order
		Menu::Page& picture = menu.page("Picture");
		picture.slider("Resolution", 0.25f, 1.0f, [this]{ return resolution; }, [this](float v){ resolution = v; }, [](float v){ return std::to_string((int)(v * 100.0f + 0.5f)) + " %"; });
		picture.slider("Mouse speed", 0.3f, 2.5f, []{ return ChaseCamera::mouseSpeed; }, [](float v){ ChaseCamera::mouseSpeed = v; }, [](float v){ return std::to_string((int)(v * 100.0f + 0.5f)) + " %"; });
		picture.toggle("Map", &showMap);
		picture.toggle("Show where to go", &showTarget);
		picture.line("Pictures per second", [this]{ return framesPerSecond ? std::to_string((int)(framesPerSecond() + 0.5f)) : std::string("-"); });
		world.addSettings(menu);

		Menu::Page& sound = menu.page("Sound");
		auto percent = [](float v){ return std::to_string((int)(v * 100.0f + 0.5f)) + " %"; };
		sound.slider("Everything", 0.0f, 1.0f, [this]{ return volume; }, [this](float v){ volume = v; }, percent);
		sound.slider("Buggy engines", 0.0f, 1.5f, [this]{ return engineVolume; }, [this](float v){ engineVolume = v; }, percent);

		params->airplane.addSettings(menu);
		params->cloudSystem.addSettings(menu);

		Menu::Page& keys = menu.page("Keys");
		const char* const list[][2] = {{"W A S D", "sail, ride, walk, drive or fly"}, {"Up, Down", "nose of the airplane"}, {"Mouse", "look around"}, {"C", "look from the other side"}, {"B", "boat, horse, buggy, airplane"},
			{"Space", "load, drop a package, handbrake"}, {"L", "lights"}, {"E", "get off the horse, or on"}, {"H", "whistle for the horse"}, {"P", "stroke a horse"}, {"G", "wave at somebody"}, {"Shift", "run"}, {"Q", "take out the revolver, or put it away"}, {"Right, left mouse button", "aim and shoot, from the horse too"},
			{"R", "rain or snow"}, {"F", "winter or summer"}, {"N", "night or the next day"}, {"Esc, M", "this menu, also to leave the game"}};
		for (const auto& k : list) keys.line(k[0], [text = std::string(k[1])]{ return text; });

		menu.action("Continue", [this]{ menu.show(false); });
		menu.action("Leave the game", []{ if (GLFWwindow* window = glfwGetCurrentContext()) glfwSetWindowShouldClose(window, GLFW_TRUE); });
	}

}