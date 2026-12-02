local Appearance = {
    Tiles = 8,
    FlowU = 0.15,
    FlowV = -0.065,
    SubmergedMargin = 0.15,
    SignOffset = Vector.new(6.5, 0, 0.85),
    Message = "상동호수공원 도착~",
}

local Surface, Rider, Camera, Sign, Caption, Shadow
local OffsetU, OffsetV = 0, 0
local Showing = false

local function SetArrivalVisible(Visible)
    if Showing == Visible then return end
    Showing = Visible
    local Text = Visible and Appearance.Message or ""
    Caption:SetText(Text)
    Shadow:SetText(Text)
end

local function IsUnderSurface(Position, Minimum, Maximum, WaterHeight)
    return Position.x >= Minimum.x and Position.x <= Maximum.x and
        Position.y >= Minimum.y and Position.y <= Maximum.y and
        Position.z <= WaterHeight - Appearance.SubmergedMargin
end

function BeginPlay()
    Surface = assert(Actor:GetComponentByClass("UStaticMeshComponent"))
    Rider = assert(World.FindActor("Inzikawa"))
    Camera = assert(World.FindActor("Inzikawa Follow Camera"))
    Sign = assert(World.FindActor("Lake Arrival Sign"))
    Caption = assert(Sign:GetComponentByName("Arrival Text"))
    Shadow = assert(Sign:GetComponentByName("Arrival Text Shadow"))
    assert(Surface:SetUVTransform(Script, Appearance.Tiles, Appearance.Tiles, OffsetU, OffsetV))
    assert(Script:SetTickGroup(TickGroup.PostUpdateWork))
end

function Tick(DeltaTime)
    OffsetU = (OffsetU + Appearance.FlowU * DeltaTime) % 1
    OffsetV = (OffsetV + Appearance.FlowV * DeltaTime) % 1
    Surface:SetUVTransform(Script, Appearance.Tiles, Appearance.Tiles, OffsetU, OffsetV)

    local Minimum, Maximum = Surface:GetWorldBounds()
    local WaterHeight = Actor:GetActorLocation().z
    local Pose = Camera:GetActorTransform()
    local Inside = IsUnderSurface(Rider:GetActorLocation(), Minimum, Maximum, WaterHeight) and
        IsUnderSurface(Pose.Location, Minimum, Maximum, WaterHeight)
    if Inside then
        local Position = Pose.Location + Pose.Rotation:RotateVector(Appearance.SignOffset)
        Pose.Location = Vector.new(Position.x, Position.y, math.min(Position.z, WaterHeight - Appearance.SubmergedMargin))
        Sign:SetActorTransform(Pose)
    end
    SetArrivalVisible(Inside)
end

function EndPlay()
    if Showing and Sign:IsValid() then SetArrivalVisible(false) end
    if Surface and Surface:IsValid() then Surface:ClearUVTransform(Script) end
end
