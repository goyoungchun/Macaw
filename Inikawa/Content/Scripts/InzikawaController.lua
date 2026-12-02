local Settings = {
    ForwardSpeed = 7.5,
    ReverseSpeed = 2.8,
    SteeringInputScale = 0.70,
    ResetBelowZ = -300,
    ExhaustMinSpeed = 0.08,
    ExhaustInterval = 0.18,
    ExhaustPlayTime = 2,
    ExhaustPauseTime = 2,
    CameraDistance = 5.25,
    CameraHeight = 0.66,
    CameraClearance = 0.18,
    CameraLag = 9,
    LookSensitivity = 0.003,
    InitialOrbit = math.rad(-31),
    InitialPitch = math.rad(-25),
}

local ExhaustClipCount = 13
local ExhaustMaxClipLength = 0.170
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

local function InputAxis(Positive, Negative, AlternatePositive, AlternateNegative)
    local PositiveDown = Input.IsDown(Positive) or (AlternatePositive ~= nil and Input.IsDown(AlternatePositive))
    local NegativeDown = Input.IsDown(Negative) or (AlternateNegative ~= nil and Input.IsDown(AlternateNegative))
    return (PositiveDown and 1 or 0) - (NegativeDown and 1 or 0), PositiveDown or NegativeDown
end

local function Find(Name)
    local Result = assert(World.FindActor(Name), "Missing scene actor: " .. Name)
    return Result
end

local function UpdateExhaust(TravelSpeed, DirectionHeld, DeltaTime)
    local Moving = TravelSpeed >= Settings.ExhaustMinSpeed
    if State.ExhaustMoving ~= Moving then
        State.ExhaustMoving = Moving
        for _, Exhaust in ipairs(State.Exhausts) do
            Exhaust:SetParticleLODLevel(Moving and 1 or 0)
        end
    end

    -- Leave the active clip alone on release and give it room to finish before each pause.
    State.ExhaustTime = State.ExhaustTime + DeltaTime
    if not Moving or not DirectionHeld then
        State.ExhaustCycleTime = nil
        return
    end
    if not Audio then return end

    if State.ExhaustCycleTime ~= nil then
        local CycleDuration = Settings.ExhaustPlayTime + Settings.ExhaustPauseTime
        State.ExhaustCycleTime = (State.ExhaustCycleTime + DeltaTime) % CycleDuration
    elseif State.ExhaustTime >= Settings.ExhaustInterval then
        State.ExhaustCycleTime = 0
    end
    if State.ExhaustTime < Settings.ExhaustInterval or
        State.ExhaustCycleTime > Settings.ExhaustPlayTime - ExhaustMaxClipLength then return end

    local Clip = State.ExhaustClip
    Audio.PlayWave(string.format("Audio/Exhaust/Dal_%02d.wav", Clip))
    State.ExhaustTime = 0
    State.ExhaustClip = Clip % ExhaustClipCount + 1
end

local function Reset()
    assert(Actor:SetActorTransform(State.Spawn))
    assert(State.Movement:ResetDrive(), "The PhysX 2W motorcycle is not registered")
    State.Movement:SetDriveInput(0, 1, 0)
    State.Orbit = Settings.InitialOrbit
    State.Pitch = Settings.InitialPitch
    State.CameraYaw = math.rad(State.Spawn:GetRotator().Yaw) + State.Orbit
    State.ArmLength = Settings.CameraDistance
    UpdateExhaust(0, false, 0)
end

local function UpdateDriving()
    local Throttle, ThrottleHeld = InputAxis(Key.W, Key.S, Key.Up, Key.Down)
    local Steering, SteeringHeld = InputAxis(Key.D, Key.A, Key.Right, Key.Left)
    local _, Speed = State.Movement:GetDriveState()
    local Brake = 0
    if Input.IsDown(Key.Space) then
        Throttle, Brake = 0, 1
    elseif Throttle == 0 then
        Brake = math.abs(Speed) < 0.2 and 0.35 or 0.08
    else
        local Limit = Throttle < 0 and Settings.ReverseSpeed or Settings.ForwardSpeed
        -- Taper the pedal near the speed limit and let PhysX apply the forces.
        local SpeedInGear = Speed * Throttle
        Throttle = Throttle * Clamp(Limit - SpeedInGear, 0, 1)
        Brake = Clamp(SpeedInGear - Limit, 0, 0.3)
    end
    State.Movement:SetDriveInput(Throttle, Brake, Steering * Settings.SteeringInputScale)
    return math.abs(Speed), ThrottleHeld or SteeringHeld
end

local function UpdateSpringArm(Step)
    local MouseX, MouseY = Input.GetMouseDelta()
    State.Orbit = WrapAngle(State.Orbit + MouseX * Settings.LookSensitivity)
    State.Pitch = Clamp(State.Pitch - MouseY * Settings.LookSensitivity, -1.08, -0.08)
    local Follow = 1 - math.exp(-Settings.CameraLag * Step)
    local Heading = math.rad(Actor:GetActorTransform():GetRotator().Yaw)
    State.CameraYaw = WrapAngle(State.CameraYaw + WrapAngle(Heading + State.Orbit - State.CameraYaw) * Follow)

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
    State.Movement = assert(Actor:GetComponentByClass("UVehicleMovementComponent2W"), "Missing Vehicle2W")
    State.SpringArm = Find("Inzikawa Spring Arm")
    State.Camera = Find("Inzikawa Follow Camera")
    State.Exhausts = {}
    if Component.SetParticleLODLevel then
        for _, Name in ipairs({ "Motorcycle Exhaust Left", "Motorcycle Exhaust Right" }) do
            local Exhaust = Actor:GetComponentByName(Name)
            if Exhaust then table.insert(State.Exhausts, Exhaust) end
        end
    end
    State.ExhaustTime = Settings.ExhaustInterval
    State.ExhaustClip = 1
    assert(World.SetActiveCamera(State.Camera))
    assert(Script:SetTickGroup(TickGroup.PostPhysics))
    Reset()
    UpdateSpringArm(0)
end

function Tick(DeltaTime)
    local Step = Clamp(DeltaTime, 0, 0.05)
    if Input.WasPressed(Key.R) or Actor:GetActorLocation().z < Settings.ResetBelowZ then
        Reset()
    elseif Step > 0 then
        local TravelSpeed, DirectionHeld = UpdateDriving()
        UpdateExhaust(TravelSpeed, DirectionHeld, DeltaTime)
    end
    UpdateSpringArm(Step)
end

function EndPlay()
    UpdateExhaust(0, false, 0)
    if Audio then Audio.Stop() end
end
