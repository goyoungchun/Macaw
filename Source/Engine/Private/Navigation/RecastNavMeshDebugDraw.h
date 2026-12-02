#pragma once

class dtNavMesh;

namespace Engine {

    class FPrimitiveDrawInterface;

    void DrawRecastNavMesh(Engine::FPrimitiveDrawInterface& DrawInterface, const dtNavMesh& Mesh);

}
