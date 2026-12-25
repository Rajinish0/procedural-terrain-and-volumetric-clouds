#include "endless_terrain.h"
#include "BS_thread_pool.h"
#include <algorithm>


/*
For every point: how high do the mountains rise in the directions where the sun and the moon can be?
A point is in the shadow when they are lower than that, so the shadows can move without baking again.
Works on world positions only, so neighbouring chunks agree on their shared edge.
*/
static std::vector<glm::u8vec4> bakeHorizons(const Perlin2d& perlin, int size, glm::vec2 center, float scale){
	const float unit = SCALE / chunkSize; // world units per grid cell
	const float maxH = REngine::MAX_TERRAIN_HEIGHT;
	const float REACH = 260.0f, CELL = 2.5f;

	auto height = [&](glm::vec2 world, int octaves){
		glm::vec2 p = world / unit * scale;
		return perlin.terrainHeight(p.x, p.y, octaves) * maxH;
	};

	// the same places are needed again and again, so look them up in a grid
	const glm::vec2 middle = center * unit;
	const float half = 0.5f * (float)(size - 1) * unit + REACH + CELL;
	const glm::ivec2 first(glm::floor((middle - half) / CELL));
	const int n = (int)std::ceil(2.0f * half / CELL) + 3;
	std::vector<float> grid(n * n);
	for (int i = 0; i < n; ++i)
		for (int j = 0; j < n; ++j)
			grid[i * n + j] = height(glm::vec2(first + glm::ivec2(j, i)) * CELL, 4);
	auto lookUp = [&](glm::vec2 world){
		glm::vec2 p = world / CELL - glm::vec2(first);
		int j = (int)p.x, i = (int)p.y;
		float fx = p.x - j, fy = p.y - i;
		const float* g = &grid[i * n + j];
		return (g[0] * (1 - fx) + g[1] * fx) * (1 - fy) + (g[n] * (1 - fx) + g[n + 1] * fx) * fy;
	};

	glm::vec2 directions[SunPath::HORIZONS];
	for (int k = 0; k < SunPath::HORIZONS; ++k)
		directions[k] = SunPath::compassDirection(glm::pi<float>() * k / (SunPath::HORIZONS - 1));

	std::vector<glm::u8vec4> horizons(3 * LIGHT_SIZE * LIGHT_SIZE);
	for (int i = 0; i < LIGHT_SIZE; ++i){
		for (int j = 0; j < LIGHT_SIZE; ++j){
			glm::vec2 cell((float)j / (LIGHT_SIZE - 1) - 0.5f, 0.5f - (float)i / (LIGHT_SIZE - 1));
			glm::vec2 world = (center + cell * (float)(size - 1)) * unit;
			float h = height(world, 5);
			const int texel = funcs::flatten(i, j, LIGHT_SIZE);
			auto store = [&](int channel, float value){
				horizons[(channel / 4) * LIGHT_SIZE * LIGHT_SIZE + texel][channel % 4] = (glm::u8)(value * 255.0f + 0.5f);
			};

			for (int k = 0; k < SunPath::HORIZONS; ++k){
				float slope = 0.0f;
				for (float t = 4.0f; t < REACH; t *= 1.32f){
					if (h + 1.0f + t * slope > maxH) break; // nothing is that high
					slope = std::max(slope, (lookUp(world + directions[k] * t) - h - 1.0f) / t);
				}
				store(k, std::atan(slope) / glm::half_pi<float>());
			}

			float around = 0.0f;
			const float r = 13.0f;
			for (glm::vec2 o : {glm::vec2(r, 0), glm::vec2(-r, 0), glm::vec2(0, r), glm::vec2(0, -r)})
				around += lookUp(world + o) * 0.25f;
			store(SunPath::HORIZONS, glm::clamp(0.8f - (around - h) / 22.0f, 0.25f, 1.0f));
		}
	}
	return horizons;
}

_chunkData generateChunkData(int size, glm::vec2 center = glm::vec2(0.0f)){
	_chunkData data(VEC4_VEC(size * size));
	int v_size = size + 2;
	FLOAT_VEC v( ( v_size ) * ( v_size )  );
	float tlX = (size - 1)/-2.0f;
	float tlY = (size - 1)/2.0f;
	float x, y;
	float scale = (SCALE/chunkSize)/200.0f;
	static const Perlin2d perlin(256, 8);
	for (int i =-1; i < size + 1; ++i){
		for (int j =-1; j < size + 1; ++j){
			x = (center.x + tlX + (float)j) * scale;
			y = (center.y + tlY - (float)i) * scale;
			float p = perlin.terrainHeight(x, y, 8);
			v[funcs::flatten(i + 1, j + 1, v_size )] = p;
		}
	}

	auto vFunc = [v_size](int i, int j) -> int{return funcs::flatten(i + 1, j + 1, v_size);};

	const std::vector< std::pair<std::pair<int, int>, std::pair<int, int>>> dpairs 
															{ { {1, 0}, {1, 1} },
															   { {1, 1}, {0, 1}},
															   { {0, 1}, {-1, 0} },
															   { {-1, 0}, {-1, -1} },
															   { {-1, -1}, {0, -1}},
															   { {0, -1}, {1, 0} }
															};

	for (int i =0; i < size; ++i){
		for (int j =0; j < size; ++j){
			float height = v[ vFunc(i, j) ];
			glm::vec3 norm(0.0f);
			for (auto [p1, p2] : dpairs){
				auto [dy1, dx1] = p1;
				auto [dy2, dx2] = p2;
				float height2 = v[ vFunc(i+dy1, j+dx1) ];
				float height3 = v[ vFunc(i+dy2, j+dx2) ];
				glm::vec3 v1 = glm::vec3(((float)j),  height * REngine::MAX_TERRAIN_HEIGHT, (float)i);
				glm::vec3 v2 = glm::vec3(((float)j+dx1),  height2 * REngine::MAX_TERRAIN_HEIGHT, (float)(i+dy1));
				glm::vec3 v3 = glm::vec3(((float)j+dx2),  height3 * REngine::MAX_TERRAIN_HEIGHT, (float)(i+dy2));

				glm::vec3 dy = v2 - v1;
				glm::vec3 dx = v3 - v1;
				norm += glm::cross(dy, dx);
			}
			norm.z = -norm.z; // row i of the mesh is at z = -i
			norm = glm::normalize(norm);
			norm = (norm + 1.0f)/2.0f;
			data.heights_and_normals[funcs::flatten(i, j, size)] = glm::vec4(height, norm.x, norm.y, norm.z);
		} 
	}
	data.horizons = bakeHorizons(perlin, size, center, scale);
	return data;
}


FLOAT_VEC generateHeightData(int size, glm::vec2 center = glm::vec2(0.0f)){
	Perlin2d perlin;
	FLOAT_VEC v(size * size);

	/*
	 TO DO:
		create a padded mesh s.t the edges are only used for normal calculation
		the normals should be passed via a texture to the shader
		FLOAT_VEC normal_vecs(size * size);

		this should help remove the line b/w the chunks
	*/

	// FLOAT_VEC normals(size * size);
	float tlX = (size - 1)/-2.0f;
	float tlY = (size - 1)/2.0f;
	float x, y;
	float scale = 10.0f/chunkSize;
	float bsz = 10.0f / (float) (size - 1);
	float startx = -10.0f / 2.0f;
	float starty = 10.0f / 2.0f;
	for (unsigned int i =0; i < size; ++i){
		for (unsigned int j =0; j < size; ++j){
			// float xx = startx + bsz * j;
			// float yy = starty - bsz * i;
			// float cxx = (center.x / chunkSize) * 10.0f;
			// float cyy = (center.y / chunkSize) * 10.0f;
			x = (center.x + tlX + (float)j) * scale;
			y = (center.y + tlY - (float)i) * scale;
			float p = perlin.perlin(x, y) ;
			// glm::vec3 v1 (i, p, j);
			// glm::vec3 v2 (i + 1, )
			// // std::cout << p << std::endl;
			v[funcs::flatten(i, j, size)] = p;
		}
	}

	return v;
}

void requestHeightData(UI size, glm::vec2 center, std::function<void(FLOAT_VEC)> callback){
	/*
	TO DO:
		change generateHeightData to generateChunkData
	*/
	std::thread([=](){
		FLOAT_VEC v = generateHeightData(size, center);
		callback(v);
	}
	).detach();
}

BS::thread_pool pool;

void requestChunkData(int size, glm::vec2 center, std::function<void(_chunkData)> callback){
	// std::thread([=](){
	//     _chunkData data = generateChunkData(size, center);
	//     callback(data);
	// }
	// ).detach();

	pool.submit_task([=](){
		_chunkData data = generateChunkData(size, center);
		callback(data);
	});
}

HeightMapWrapper::HeightMapWrapper(int size, glm::vec2 center)
:size(size), center(center), pending(std::make_shared<Pending>()){
	glGenTextures(1, &texture);
	glGenTextures(1, &lightTexture);
	requestChunkData(size, center, [p = pending](_chunkData d){
		p->data = std::move(d);
		p->done = true;
	});
}

void HeightMapWrapper::makeReady(){
	auto upload = [](GLuint id, GLint internalFormat, int size, GLenum format, GLenum type, const void* data){
		glBindTexture(GL_TEXTURE_2D, id);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, size, size, 0, format, type, data);
		glGenerateMipmap(GL_TEXTURE_2D);
	};
	const _chunkData& d = pending->data;
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	upload(texture, GL_RGBA32F, size, GL_RGBA, GL_FLOAT, d.heights_and_normals.data());

	glBindTexture(GL_TEXTURE_2D_ARRAY, lightTexture);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, LIGHT_SIZE, LIGHT_SIZE, 3, 0, GL_RGBA, GL_UNSIGNED_BYTE, d.horizons.data());
	glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
	glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glBindTexture(GL_TEXTURE_2D, 0);

	isReady = true;
	pending.reset();
}

void HeightMapWrapper::update(){
	if (!isReady && pending->done)
		makeReady();
}

bool HeightMapWrapper::ready(){
	return isReady;
}

void HeightMapWrapper::bind(){
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, texture);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D_ARRAY, lightTexture);
}

HeightMapWrapper::~HeightMapWrapper(){
	glDeleteTextures(1, &texture);
	glDeleteTextures(1, &lightTexture);
}

EndlessTerrain::EndlessTerrain(Camera& player, int size, float scale)
		:player(player), size(size), chunkSize(size - 1), scale(scale), history(400)
	{
		proj = glm::perspective(glm::radians(45.0f), (float)REngine::WIDTH / REngine::HEIGHT,
								REngine::NEAR_VIEW, REngine::FAR_VIEW);
		for (int step : LOD_STEPS)
			LODMeshes.push_back(funcs::genPlane2(size, step));

		int r = (int)std::ceil(VIEW_RADIUS);
		for (int i = -r; i <= r; ++i)
			for (int j = -r; j <= r; ++j)
				if (i*i + j*j <= VIEW_RADIUS * VIEW_RADIUS)
					offsets.push_back({j, i});
		std::sort(offsets.begin(), offsets.end(), [](glm::ivec2 a, glm::ivec2 b){
			return a.x*a.x + a.y*a.y < b.x*b.x + b.y*b.y;
		});
	}

void EndlessTerrain::update(){}

// true unless the box is completely outside of one of the frustum planes
static bool boxInFrustum(const glm::mat4& viewProj, glm::vec3 lo, glm::vec3 hi){
	glm::mat4 rows = glm::transpose(viewProj);
	for (int axis = 0; axis < 3; ++axis){
		for (float sign : {1.0f, -1.0f}){
			glm::vec4 plane = rows[3] + sign * rows[axis];
			glm::vec3 farthest(plane.x > 0 ? hi.x : lo.x, plane.y > 0 ? hi.y : lo.y, plane.z > 0 ? hi.z : lo.z);
			if (glm::dot(glm::vec3(plane), farthest) + plane.w < 0.0f) return false;
		}
	}
	return true;
}

void EndlessTerrain::draw(Shader& shader, int lodBias){

	int x = std::floor(player.position.x / scale + 0.5f);
	int y = std::floor(player.position.z / scale + 0.5f);

	glm::vec3 dir = player.direction;
	glm::mat4 viewProj = proj * player.getView();
	int uploads = 0;

	shader.use();
	shader.setInt("heightMap", 1);
	shader.setInt("lightMap", 2);

	for (glm::ivec2 offset : offsets){
		int ni = y + offset.y,
			nj = x + offset.x;

		// chunks a bit behind the player are generated too, so that turning around doesn't reveal holes
		if (dir.x * offset.x + dir.z * offset.y < -2.5f) continue;
		if (history.count( {ni, nj} ) == 0)
			history.insert({ni, nj}, std::make_shared<HeightMapWrapper>(size, glm::vec2((float)nj *chunkSize, (float)ni * chunkSize)));

		std::shared_ptr<HeightMapWrapper> chunk = history[{ni, nj}];
		if (!chunk->ready() && uploads < UPLOADS_PER_DRAW){
			chunk->update();
			uploads += chunk->ready();
		}
		if (!chunk->ready()) continue;

		glm::vec3 center((float)nj * scale, 0.0f, (float)ni * scale);
		if (!boxInFrustum(viewProj, center + glm::vec3(-scale/2, -0.45f * REngine::MAX_TERRAIN_HEIGHT, -scale/2),
									center + glm::vec3( scale/2,  REngine::MAX_TERRAIN_HEIGHT,  scale/2)))
			continue;

		glm::mat4 model = glm::translate(glm::mat4(1.0f), center);
		model = glm::scale(model, glm::vec3(scale/float(chunkSize), 1.0f, scale/float(chunkSize)));
		shader.setMatrix("model", model);
		chunk->bind();

		float dist = glm::length(glm::vec2(offset));
		int lod = (dist < 1.5f ? 0 : dist < 3.0f ? 1 : dist < 6.0f ? 2 : 3) + lodBias;
		LODMeshes[std::min(lod, (int)LODMeshes.size() - 1)].draw(shader);
	}
}


const E_T_TYPES::PAIR_HEIGHT_LRU_CACHE &
EndlessTerrain::getHistory()
{
	return this->history;
}