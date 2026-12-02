#include "Navigation/RecastNavMeshDebugDraw.h"

#include "Engine/FPrimitiveDrawInterface.h"
#include "Navigation/RecastHelpers.h"

#include <recastnavigation/DebugDraw.h>
#include <recastnavigation/DetourDebugDraw.h>

namespace Engine {

    namespace {

        class FNavMeshDebugDraw final : public duDebugDraw {
        public:
            explicit FNavMeshDebugDraw(Engine::FPrimitiveDrawInterface& DrawInterface);

        public:
            void depthMask(bool State) override;
            void texture(bool State) override;
            void begin(duDebugDrawPrimitives Primitive, float Size) override;
            void vertex(const float* Position, unsigned int Color) override;
            void vertex(float X, float Y, float Z, unsigned int Color) override;
            void vertex(const float* Position, unsigned int Color, const float* UV) override;
            void vertex(float X, float Y, float Z, unsigned int Color, float U, float V) override;
            void end() override;

        private:
            Engine::FPrimitiveDrawInterface& mDrawInterface;
            Core::TStaticArray<Engine::FDrawVertex, 3> mVertices{};
            duDebugDrawPrimitives mPrimitive{};
            Index_t mVertexCount{};
            float mSize{1.0f};
            bool mDepthWrite{true};
        };

        FNavMeshDebugDraw::FNavMeshDebugDraw(Engine::FPrimitiveDrawInterface& DrawInterface)
			: mDrawInterface{DrawInterface} {
        }

        void FNavMeshDebugDraw::depthMask(bool State) {
            mDepthWrite = State;
        }

        void FNavMeshDebugDraw::texture(bool) {
        }

        void FNavMeshDebugDraw::begin(duDebugDrawPrimitives Primitive, float Size) {
            mPrimitive = Primitive;
            mSize = Size;
            mVertexCount = 0;
        }

        void FNavMeshDebugDraw::vertex(const float* Position, unsigned int Color) {
            if (mPrimitive != DU_DRAW_LINES && mPrimitive != DU_DRAW_TRIS) {
                return;
            }

            constexpr float ByteScale{1.0f / 255.0f};
            const FVector4 Rgba{static_cast<float>(Color & 0xffu) * ByteScale, static_cast<float>((Color >> 8) & 0xffu) * ByteScale, static_cast<float>((Color >> 16) & 0xffu) * ByteScale, static_cast<float>(Color >> 24) * ByteScale};
            const FVector DrawOffset{0.0f, 0.0f, 0.1f};
            mVertices[mVertexCount++] = {Engine::FromRecastPosition(Position) + DrawOffset, Rgba};

            if (mPrimitive == DU_DRAW_LINES && mVertexCount == 2) {
                const auto& FirstColor{mVertices[0].mColor};
                mDrawInterface.DrawLine(mVertices[0].mPosition, mVertices[1].mPosition, {FirstColor.x, FirstColor.y, FirstColor.z}, true, mSize, FirstColor.w, mDepthWrite);
                mVertexCount = 0;
            } else if (mPrimitive == DU_DRAW_TRIS && mVertexCount == 3) {
                mDrawInterface.DrawTriangle(mVertices[0], mVertices[1], mVertices[2]);
                mVertexCount = 0;
            }
        }

        void FNavMeshDebugDraw::vertex(float X, float Y, float Z, unsigned int Color) {
            const float Position[]{X, Y, Z};
            vertex(Position, Color);
        }

        void FNavMeshDebugDraw::vertex(const float* Position, unsigned int Color, const float*) {
            vertex(Position, Color);
        }

        void FNavMeshDebugDraw::vertex(float X, float Y, float Z, unsigned int Color, float, float) {
            vertex(X, Y, Z, Color);
        }

        void FNavMeshDebugDraw::end() {
            mVertexCount = 0;
        }

    }

    void DrawRecastNavMesh(Engine::FPrimitiveDrawInterface& DrawInterface, const dtNavMesh& Mesh) {
        FNavMeshDebugDraw Draw{DrawInterface};
        duDebugDrawNavMesh(&Draw, Mesh, DU_DRAWNAVMESH_COLOR_TILES | DU_DRAWNAVMESH_OFFMESHCONS);
    }

}
