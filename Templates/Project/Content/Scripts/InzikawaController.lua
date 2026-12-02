local Settings = {
    ForwardSpeed = 7.5,
    ReverseSpeed = 2.8,
    Acceleration = 6.5,
    CoastDeceleration = 5.0,
    BrakeDeceleration = 19.0,
    TurnSpeed = 1.8,
    SteeringAngle = math.rad(14),
    SteeringResponse = 14,
    LeanAngle = math.rad(10),
    LeanFullSpeed = 5,
    LeanResponse = 8,
    Gravity = 18.0,
    WheelRadius = 0.2716465,
    CameraDistance = 5.25,
    CameraHeight = 0.22,
    CameraClearance = 0.18,
    CameraLag = 9,
    LookSensitivity = 0.003,
    InitialOrbit = math.rad(-31),
    InitialPitch = math.rad(-25),
}

local Forward = Vector.new(1, 0, 0)
local Right = Vector.new(0, 1, 0)
local Up = Vector.new(0, 0, 1)
local State = {}

local function Clamp(Value, Minimum, Maximum)
    return math.max(Minimum, math.min(Value, Maximum))
end

local function WrapAngle(Angle)
    return (Angle + math.pi) % (2 * math.pi) - math.pi
end

local function InputAxis(Positive, Negative)
    return (Input.IsDown(Positive) and 1 or 0) - (Input.IsDown(Negative) and 1 or 0)
end

local function Find(Name)
    local Result = assert(World.FindActor(Name), "Missing scene actor: " .. Name)
    return Result
end

local function SetWheelRotation(Wheel, Rotation)
    local Pose = Wheel:GetActorTransform()
    Pose.Rotation = Rotation:Normalized()
    Wheel:SetActorTransform(Pose)
end

local function UpdateMotorcyclePose(Heading)
    -- Bank the visual assembly around the ground-level pivot. The collision body stays upright.
    local Bike = (Heading * Quat.new(Forward, State.Lean)):Normalized()
    State.LeanPivot:SetComponentRotation(Bike)
    local Roll = Quat.new(Right, State.WheelAngle)
    SetWheelRotation(State.FrontWheel, Bike * Quat.new(Up, State.Steering * Settings.SteeringAngle) * Roll)
    SetWheelRotation(State.RearWheel, Bike * Roll)
end

local function Reset()
    Actor:SetActorTransform(State.Spawn)
    State.Speed = 0
    State.FallSpeed = 0
    State.Heading = math.rad(State.Spawn:GetRotator().Yaw)
    State.Steering = 0
    State.Lean = 0
    State.WheelAngle = 0
    State.Orbit = Settings.InitialOrbit
    State.Pitch = Settings.InitialPitch
    State.CameraYaw = State.Heading + State.Orbit
    State.ArmLength = Settings.CameraDistance
    UpdateMotorcyclePose(Quat.new(Up, State.Heading))
end

local function UpdateDriving(Step)
    local Throttle = InputAxis(Key.W, Key.S)
    local Steering = InputAxis(Key.D, Key.A)
    local Brake = Input.IsDown(Key.Space)
    local Target = Brake and 0 or Throttle * (Throttle < 0 and Settings.ReverseSpeed or Settings.ForwardSpeed)
    local Rate = Brake and Settings.BrakeDeceleration or (Throttle == 0 and Settings.CoastDeceleration or Settings.Acceleration)
    State.Speed = State.Speed + Clamp(Target - State.Speed, -Rate * Step, Rate * Step)
    State.Steering = State.Steering + (Steering - State.Steering) * (1 - math.exp(-Settings.SteeringResponse * Step))

    local Turn = State.Steering * Settings.TurnSpeed * Clamp(State.Speed / 2, -1, 1) * Step
    if Turn ~= 0 then
        State.Heading = WrapAngle(State.Heading + Turn)
        local Pose = Actor:GetActorTransform()
        Pose.Rotation = Quat.new(Up, State.Heading)
        Actor:SetActorTransform(Pose)
    end

    local Heading = Quat.new(Up, State.Heading)
    local Direction = Heading:RotateVector(Forward)
    local Start = Actor:GetActorLocation()
    if State.Speed ~= 0 then
        local _, Hit = Actor:AddActorWorldOffset(Direction * (State.Speed * Step), true)
        if Hit.BlockingHit then State.Speed = 0 end
    end

    State.FallSpeed = State.FallSpeed - Settings.Gravity * Step
    local _, Floor = Actor:AddActorWorldOffset(Up * (State.FallSpeed * Step), true)
    if Floor.BlockingHit then State.FallSpeed = 0 end

    local End = Actor:GetActorLocation()
    if End.z < -4 then
        Reset()
        return
    end

    -- Use the distance accepted by the collision sweep, including reverse.
    local Distance = (End.x - Start.x) * Direction.x + (End.y - Start.y) * Direction.y
    State.WheelAngle = WrapAngle(State.WheelAngle + Distance / Settings.WheelRadius)
    local TravelWeight = Clamp(math.abs(Distance) / (Step * Settings.LeanFullSpeed), 0, 1)
    local TargetLean = -State.Steering * Settings.LeanAngle * TravelWeight
    State.Lean = State.Lean + (TargetLean - State.Lean) * (1 - math.exp(-Settings.LeanResponse * Step))
    UpdateMotorcyclePose(Heading)
end

local function UpdateSpringArm(Step)
    local MouseX, MouseY = Input.GetMouseDelta()
    State.Orbit = WrapAngle(State.Orbit + MouseX * Settings.LookSensitivity)
    State.Pitch = Clamp(State.Pitch - MouseY * Settings.LookSensitivity, -1.08, -0.08)
    local Follow = 1 - math.exp(-Settings.CameraLag * Step)
    State.CameraYaw = WrapAngle(State.CameraYaw + WrapAngle(State.Heading + State.Orbit - State.CameraYaw) * Follow)

    local Rotation = (Quat.new(Up, State.CameraYaw) * Quat.new(Right, -State.Pitch)):Normalized()
    local Target = Actor:GetActorLocation() + Up * Settings.CameraHeight
    local Back = Rotation:RotateVector(Forward * -1)
    local Side = Rotation:RotateVector(Right) * Settings.CameraClearance
    local Height = Rotation:RotateVector(Up) * Settings.CameraClearance
    local Limit = Settings.CameraDistance
    -- Probe the center and edges of the camera corridor.
    for _, Origin in ipairs({ Target, Target + Side, Target - Side, Target + Height, Target - Height }) do
        local Hit = World.Raycast(Origin, Back, Actor)
        if Hit.IsHit then Limit = math.min(Limit, math.max(0, Hit.Distance - Settings.CameraClearance)) end
    end
    State.ArmLength = math.min(Limit, State.ArmLength + (Limit - State.ArmLength) * Follow)

    local Pivot = State.SpringArm:GetActorTransform()
    Pivot.Location = Target
    Pivot.Rotation = Rotation
    State.SpringArm:SetActorTransform(Pivot)
    State.Camera:SetActorLocation(Target + Back * State.ArmLength)
end

function BeginPlay()
    State.Spawn = Actor:GetActorTransform()
    State.LeanPivot = assert(Actor:GetComponentByName("Motorcycle Lean Pivot"), "Missing motorcycle lean pivot")
    State.FrontWheel = Find("Inzikawa Front Wheel")
    State.RearWheel = Find("Inzikawa Rear Wheel")
    State.SpringArm = Find("Inzikawa Spring Arm")
    State.Camera = Find("Inzikawa Follow Camera")
    assert(World.SetActiveCamera(State.Camera))
    Reset()
    UpdateSpringArm(0)
end

function Tick(DeltaTime)
    local Step = Clamp(DeltaTime, 0, 0.05)
    if Input.WasPressed(Key.R) then
        Reset()
    elseif Step > 0 then
        UpdateDriving(Step)
    end
    UpdateSpringArm(Step)
end
