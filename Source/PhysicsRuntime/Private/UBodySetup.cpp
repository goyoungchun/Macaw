/**
 * @file UBodySetup.cpp
 * @brief 하나의 바디를 이루는 충돌 형상을 보관하고 PhysX 형상으로 만듭니다.
 * @ingroup PhysicsRuntime
 */

#include "Core/Types.h"
#include "PhysicsRuntime/UBodySetup.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntime/PhysicsConversion.h"
#include "PhysicsRuntime/UPhysicalMaterial.h"
#include "Core/Log/Log.h"

#include <PxPhysicsAPI.h>
#include <algorithm>
#include <memory>
#include <utility>

namespace PhysicsRuntime {

    /**
     * @brief 충돌 형상을 PhysX 형상으로 바꿀 때 쓰는 보조 함수와 로그 범주입니다.
     */
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogPhysics, Log, All);

        /**
         * @brief 검증한 지오메트리와 로컬 자세로 강체 전용 형상을 만들어 붙입니다.
         * @param[in,out] Actor 형상을 붙일 PhysX 강체입니다.
         * @param[in] Geometry 스케일을 반영한 지오메트리입니다.
         * @param[in] LocalPose 바디 로컬 공간에서의 형상 자세입니다.
         * @param[in] Material 형상에 지정할 재질입니다.
         * @return 형상을 붙였으면 true, 지오메트리·자세가 유효하지 않거나 생성에 실패하면 false입니다.
         */
        bool AttachShape(physx::PxRigidActor& Actor, const physx::PxGeometry& Geometry, const physx::PxTransform& LocalPose, const physx::PxMaterial& Material) {
            if (!LocalPose.isValid()) {
                return false;
            }

            physx::PxShape* Shape{physx::PxRigidActorExt::createExclusiveShape(Actor, Geometry, Material)};

            if (Shape == nullptr) {
                return false;
            }

            Shape->setLocalPose(LocalPose);

            return true;
        }
    }

    /**
     * @brief 형상이 없는 바디 셋업을 구성합니다.
     */
    PhysicsRuntime::UBodySetup::UBodySetup() = default;

    /**
     * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
     */
    PhysicsRuntime::UBodySetup::~UBodySetup() = default;

    /**
     * @brief 바디를 이루는 충돌 형상 묶음을 반환합니다.
     */
    PhysicsRuntime::FKAggregateGeom& PhysicsRuntime::UBodySetup::GetAggGeom() {
        return mAggGeom;
    }

    /**
     * @brief 바디를 이루는 충돌 형상 묶음을 반환합니다.
     */
    const PhysicsRuntime::FKAggregateGeom& PhysicsRuntime::UBodySetup::GetAggGeom() const {
        return mAggGeom;
    }

    void PhysicsRuntime::UBodySetup::SetHeightField(Core::TArray<std::uint16_t> Samples, Uint32 SamplesPerSide, float QuadSize, float MinimumHeight, float MaximumHeight, bool SetTessFlag, Core::TArray<Uint8> QuadHoleMasks) {
        mHeightField = {std::move(Samples), SamplesPerSide, QuadSize, MinimumHeight, MaximumHeight, SetTessFlag, std::move(QuadHoleMasks)};
    }

    bool PhysicsRuntime::UBodySetup::HasHeightField() const {
        return !mHeightField.mSamples.empty();
    }

    const PhysicsRuntime::FHeightFieldData* PhysicsRuntime::UBodySetup::GetHeightField() const {
        return HasHeightField() ? &mHeightField : nullptr;
    }

    bool PhysicsRuntime::UBodySetup::AttachHeightField(physx::PxRigidActor& Actor, const FVector& Scale, const PhysicsRuntime::FPhysicsRuntime& Runtime, const physx::PxMaterial& Material) const {
        using physx::PxReal;
        constexpr Int32 MaxPackedHeight{65535};
        constexpr Int32 SampleOffset{32768};
        const Uint32 Side{mHeightField.mSamplesPerSide};
        if (Side < 2 || mHeightField.mSamples.size() != static_cast<Index_t>(Side) * Side) {
            return false;
        }
        const Index_t Quads{Side - 1};
        const auto& QuadHoleMasks{mHeightField.mQuadHoleMasks};
        if (!QuadHoleMasks.empty() && QuadHoleMasks.size() != Quads * Quads) {
            return false;
        }

        // PhysX의 로컬 X/Y/Z는 각각 행/높이/열입니다. 행은 타일 Y, 열은 타일 X에 대응합니다.
        const float RowSign{std::copysign(1.0f, Scale.y)};
        const float ColumnSign{std::copysign(1.0f, Scale.x)};
        const float UpSign{RowSign * ColumnSign};
        const physx::PxMat33 Basis{{0.0f, RowSign, 0.0f}, {0.0f, 0.0f, UpSign}, {ColumnSign, 0.0f, 0.0f}};
        const double FirstHeight{static_cast<double>(mHeightField.mMinimumHeight) * Scale.z * UpSign};
        const double LastHeight{static_cast<double>(mHeightField.mMaximumHeight) * Scale.z * UpSign};
        const double Step{std::abs(LastHeight - FirstHeight) / MaxPackedHeight};
        const double HeightScale{std::max(Step, static_cast<double>(PX_MIN_HEIGHTFIELD_Y_SCALE))};
        const double HeightOrigin{std::min(FirstHeight, LastHeight) + SampleOffset * Step};
        const double SampleScale{Step / HeightScale};
        const physx::PxTransform Pose{{0.0f, 0.0f, static_cast<float>(HeightOrigin * UpSign)}, physx::PxQuat{Basis}};
        if (!Pose.isValid() || !std::isfinite(HeightScale)) {
            return false;
        }

        Core::TArray<physx::PxHeightFieldSample> Samples(mHeightField.mSamples.size());
        constexpr physx::PxU8 Hole{physx::PxHeightFieldMaterial::eHOLE};
        for (Index_t Index{}; Index < Samples.size(); ++Index) {
            const Int32 Packed{mHeightField.mSamples[Index]};
            const Int32 Ordered{FirstHeight <= LastHeight ? Packed : MaxPackedHeight - Packed};
            auto& Sample{Samples[Index]};
            Sample.height = static_cast<physx::PxI16>(std::round((Ordered - SampleOffset) * SampleScale));
            const Index_t X{Index % Side};
            const Index_t Y{Index / Side};
            const Uint8 HoleMask{!QuadHoleMasks.empty() && X < Quads && Y < Quads ? QuadHoleMasks[Y * Quads + X] : Uint8{0}};
            Sample.materialIndex0 = (HoleMask & HeightFieldTriangle0Hole) != 0 ? Hole : physx::PxU8{0};
            Sample.materialIndex1 = (HoleMask & HeightFieldTriangle1Hole) != 0 ? Hole : physx::PxU8{0};
            if (mHeightField.mSetTessFlag) {
                Sample.setTessFlag();
            } else {
                Sample.clearTessFlag();
            }
        }

        physx::PxHeightFieldDesc Desc{};
        Desc.nbRows = Side;
        Desc.nbColumns = Side;
        Desc.samples.data = Samples.data();
        Desc.samples.stride = sizeof(physx::PxHeightFieldSample);
        const std::unique_ptr<physx::PxHeightField, PhysicsRuntime::FPhysXRelease> HeightField{
            Runtime.GetCooking()->createHeightField(Desc, Runtime.GetPhysics()->getPhysicsInsertionCallback())
        };
        const physx::PxHeightFieldGeometry Geometry{
            HeightField.get(), {}, static_cast<float>(HeightScale), mHeightField.mQuadSize * std::abs(Scale.y), mHeightField.mQuadSize * std::abs(Scale.x)
        };

        // 붙인 형상이 높이 필드 참조를 유지합니다.
        return Geometry.isValid() && AttachShape(Actor, Geometry, Pose, Material);
    }

    /**
     * @brief 바디에 지정한 물리 재질을 반환합니다.
     */
    const PhysicsRuntime::UPhysicalMaterial* PhysicsRuntime::UBodySetup::GetPhysicalMaterial() const {
        return mPhysicalMaterial.get();
    }

    /**
     * @brief 바디를 생성할 때 적용할 물리 재질의 소유권을 받습니다.
     */
    bool PhysicsRuntime::UBodySetup::SetPhysicalMaterial(std::unique_ptr<PhysicsRuntime::UPhysicalMaterial> Material) {
        if (Material != nullptr && !Material->SetOuter(this)) {
            return false;
        }

        mPhysicalMaterial = std::move(Material);

        return true;
    }

    /**
     * @brief 충돌 형상마다 PhysX 형상을 만들어 강체에 붙입니다.
     * @details 형상 크기와 중심은 각 형상의 GetScaled 규칙으로 스케일을 반영합니다.
     */
    Index_t PhysicsRuntime::UBodySetup::AddShapesToRigidActor(physx::PxRigidActor& Actor, const FVector& Scale, const PhysicsRuntime::FPhysicsRuntime& Runtime, const physx::PxMaterial* MaterialOverride) const {
        std::unique_ptr<physx::PxMaterial, PhysicsRuntime::FPhysXRelease> CustomMaterial{};
        const physx::PxMaterial* Material{Runtime.GetDefaultMaterial()};

        if (MaterialOverride != nullptr) {
            // 컴포넌트가 지정한 재질이 바디 셋업의 재질보다 우선한다.
            Material = MaterialOverride;
        } else if (mPhysicalMaterial != nullptr) {
            CustomMaterial.reset(Runtime.CreateMaterial(*mPhysicalMaterial));
            Material = CustomMaterial.get();
        }

        if (Material == nullptr) {
            MACAW_LOG(LogPhysics, Warning, "Cannot resolve a PhysX material for body setup '{}'.", GetName());

            return 0;
        }

        Index_t Attached{};

        if (HasHeightField()) {
            if (AttachHeightField(Actor, Scale, Runtime, *Material)) {
                ++Attached;
            } else {
                MACAW_LOG(LogPhysics, Warning, "Skipped invalid height field of body setup '{}'.", GetName());
            }
        }

        for (Index_t Index{}; Index < mAggGeom.mSphereElems.size(); ++Index) {
            const PhysicsRuntime::FKSphereElem Element{mAggGeom.mSphereElems[Index].GetScaled(Scale)};
            const physx::PxSphereGeometry Geometry{Element.mRadius.GetBase()};
            const physx::PxTransform LocalPose{PhysicsRuntime::ToPxVec3(Element.mCenter)};

            if (Geometry.isValid() && AttachShape(Actor, Geometry, LocalPose, *Material)) {
                ++Attached;
            } else {
                MACAW_LOG(LogPhysics, Warning, "Skipped invalid sphere element {} of body setup '{}'.", Index, GetName());
            }
        }

        for (Index_t Index{}; Index < mAggGeom.mBoxElems.size(); ++Index) {
            const PhysicsRuntime::FKBoxElem Element{mAggGeom.mBoxElems[Index].GetScaled(Scale)};
            const physx::PxBoxGeometry Geometry{PhysicsRuntime::ToPxVec3(Element.mHalfExtent)};
            const physx::PxTransform LocalPose{PhysicsRuntime::ToPxVec3(Element.mCenter), PhysicsRuntime::ToPxQuat(Element.mRotation.Quaternion())};

            if (Geometry.isValid() && AttachShape(Actor, Geometry, LocalPose, *Material)) {
                ++Attached;
            } else {
                MACAW_LOG(LogPhysics, Warning, "Skipped invalid box element {} of body setup '{}'.", Index, GetName());
            }
        }

        for (Index_t Index{}; Index < mAggGeom.mSphylElems.size(); ++Index) {
            const PhysicsRuntime::FKSphylElem Element{mAggGeom.mSphylElems[Index].GetScaled(Scale)};
            const physx::PxCapsuleGeometry Geometry{Element.mRadius.GetBase(), Element.mLength.GetBase() * 0.5f};
            const physx::PxTransform LocalPose{PhysicsRuntime::ToPxVec3(Element.mCenter), PhysicsRuntime::ToPxQuat(Element.mRotation.Quaternion()) * PhysicsRuntime::GetSphylBasis()};

            if (Geometry.isValid() && AttachShape(Actor, Geometry, LocalPose, *Material)) {
                ++Attached;
            } else {
                MACAW_LOG(LogPhysics, Warning, "Skipped invalid capsule element {} of body setup '{}'.", Index, GetName());
            }
        }

        for (Index_t Index{}; Index < mAggGeom.mConvexElems.size(); ++Index) {
            // 형상이 메시 참조를 하나 더 가지므로 쿠킹한 참조는 붙인 뒤 놓습니다. 바디가 해제되면 메시도 함께 해제됩니다.
            const std::unique_ptr<physx::PxConvexMesh, PhysicsRuntime::FPhysXRelease> Mesh{Runtime.CreateConvexMesh(mAggGeom.mConvexElems[Index])};
            const physx::PxConvexMeshGeometry Geometry{Mesh.get(), physx::PxMeshScale{PhysicsRuntime::ToPxVec3(Scale)}};

            if (Mesh != nullptr && Geometry.isValid() && AttachShape(Actor, Geometry, physx::PxTransform{physx::PxIdentity}, *Material)) {
                ++Attached;
            } else {
                MACAW_LOG(LogPhysics, Warning, "Skipped invalid convex element {} of body setup '{}'.", Index, GetName());
            }
        }

        return Attached;
    }

}
