local Settings = {
    ForwardSpeed = 7.5,
    ReverseSpeed = 2.8,
    SteeringInputScale = 0.70,
    ResetBelowZ = -300,
    ExhaustMinSpeed = 0.08,
    ExhaustInterval = 0.18,
    ExhaustPlayTime = 1.5,
    ExhaustPauseTime = 2,
    InteractionDistance = 2.35,
    InteractionHeight = 1.25,
    CameraDistance = 5.25,
    CameraHeight = 0.66,
    CameraClearance = 0.18,
    CameraLag = 9,
    LookSensitivity = 0.003,
    SquashPeriod = 0.30,
    SquashAmount = 0.11,
    InitialOrbit = math.rad(-31),
    InitialPitch = math.rad(-25),
}

local ExhaustClipCount = 13
local ExhaustMaxClipLength = 0.170
local VoicePath = "Audio/Voice/"
local RideVoices = {
    { File = "FeelTheWind.wav", Duration = 5.100 },
    { File = "SoMuchFun.wav", Duration = 1.502 },
    { File = "HavingFun.wav", Duration = 1.606 },
    { File = "WhenWillWeGetThere.wav", Duration = 2.096 },
    { File = "BlueOrGreenLight.wav", Duration = 2.664 },
}
local Conversations = {
    {
        ActorName = "Korean Azuma",
        Lines = {
            { Caption = "인직카와 : 어머니 상동 호수공원 어디로 가요?", File = "AskDirections.wav", Duration = 1.661 },
            { Caption = "어머니 : 일로 쭉 가시다가 계속 직진 하시다가 한번, 한번더 여쭤보세요", File = "GoStraight.wav", Duration = 3.656, NPCSpeaking = true },
            { Caption = "인직카와 : 이쪽방향이라고", File = "ThisWay.wav", Duration = 0.897 },
            { Caption = "인직카와 : 오케이 감사드리고", File = "Thanks.wav", Duration = 1.073 },
        },
        Followup = {
            { Caption = "어머니 : 너 망한거야~", File = "YouAreDoomed.wav", Duration = 1.419, NPCSpeaking = true },
            { Caption = "인직카와 : 왜 망했어 왜?", File = "WhyAmIDoomed.wav", Duration = 0.728 },
        },
    },
    {
        ActorName = "Student",
        Lines = {
            { Caption = "인직카와 : 그 혹시 상동호수공원 어디로 가시는지 아시나요?", File = "StudentAskDirections.wav", Duration = 2.762 },
            { Caption = "미모의 고3 학생 : 일단 쭉 가시고 다음에 또 물어보시면 ...", File = "StudentGoStraight.wav", Duration = 2.631, NPCSpeaking = true },
            { Caption = "인직카와 : 아 그래요 왜 이렇게 미인이세요?", File = "StudentCompliment.wav", Duration = 2.005 },
            { Caption = "인직카와 : 몇학년이에요?", File = "StudentAskGrade.wav", Duration = 0.805 },
            { Caption = "미모의 고3 학생 : 고3이요.", Duration = 0.9, NPCSpeaking = true },
            { Caption = "인직카와 : 고3 이에요? 공부열심히하세요~", File = "StudentStudyHard.wav", Duration = 1.288 },
        },
        Followup = {
            { Caption = "인직카와 : 서울대가세요~", File = "StudentSeoulUniversity.wav", Duration = 0.740 },
        },
    },
    {
        ActorName = "Gambbaki",
        Lines = {
            { Caption = "감빡이 : 저 진짜 감빡이에요.", File = "FanIntroduction.wav", Duration = 0.805, NPCSpeaking = true },
            { Caption = "인직카와 : 감빡이라고?", File = "FanSurprise.wav", Duration = 0.630 },
            { Caption = "인직카와 : 어제 방송 뭐했어", File = "FanAskStream.wav", Duration = 0.834 },
            { Caption = "감빡이 : ...", Duration = 0.9, NPCSpeaking = true },
            { Caption = "인직카와 : 또 안보지 이러니까 고정시청자 500따리 아니야", File = "FanViewers.wav", Duration = 2.625 },
            { Caption = "인직카와 : 형이 상동호수공원 가야하는데 길 좀 알려주라", File = "FanAskDirections.wav", Duration = 2.775 },
            { Caption = "감빡이 : 그냥 직진하면 되요.", File = "FanGoStraight.wav", Duration = 0.973, NPCSpeaking = true },
        },
    },
}
local RestScale = Vector.new(1, 1, 1)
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

    -- Let an active clip finish even when the rider releases the controls.
    State.ExhaustTime = State.ExhaustTime + DeltaTime
    State.ExhaustGap = math.max(0, State.ExhaustGap - DeltaTime)
    if State.Followup or not Moving or not DirectionHeld then
        State.ExhaustBurstTime = nil
        return
    end
    if not Audio or State.ExhaustGap > 0 then return end

    State.ExhaustBurstTime = State.ExhaustBurstTime and (State.ExhaustBurstTime + DeltaTime) or 0
    if State.ExhaustBurstTime >= Settings.ExhaustPlayTime then
        State.ExhaustBurstTime = nil
        State.ExhaustGap = Settings.ExhaustPauseTime
        local Voice = RideVoices[math.random(#RideVoices)]
        if Audio.PlayWave(VoicePath .. Voice.File) then
            -- PlayWave uses one channel. Keep it free for the entire voice clip.
            State.ExhaustGap = math.max(State.ExhaustGap, Voice.Duration + 0.05)
        end
        return
    end
    if State.ExhaustTime < Settings.ExhaustInterval or
        State.ExhaustBurstTime > Settings.ExhaustPlayTime - ExhaustMaxClipLength then return end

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

local function FindNearbyNPC()
    local Position = Actor:GetActorLocation()
    local Closest, ClosestDistance = nil, Settings.InteractionDistance ^ 2
    for _, NPC in ipairs(State.NPCs) do
        if NPC.Actor:IsValid() then
            local Offset = NPC.Actor:GetActorLocation() - Position
            local Distance = Offset.x * Offset.x + Offset.y * Offset.y
            if math.abs(Offset.z) <= Settings.InteractionHeight and Distance <= ClosestDistance then
                Closest, ClosestDistance = NPC, Distance
            end
        end
    end
    return Closest
end

local function ShowPrompt(NPC)
    local Previous = State.PromptNPC
    if Previous == NPC then return end
    if Previous and Previous.Prompt:IsValid() then Previous.Prompt:SetText("") end
    State.PromptNPC = NPC
    if NPC then NPC.Prompt:SetText("[F] 대화") end
end

local function FaceCenter(Mesh)
    local Minimum, Maximum = Mesh:GetWorldBounds()
    local Center = (Minimum + Maximum) * 0.5
    return Vector.new(Center.x, Center.y, Maximum.z - (Maximum.z - Minimum.z) * 0.25)
end

local function UpdateDialogueCamera()
    local Rider = Actor:GetActorLocation() + State.RiderFaceOffset
    local Partner = State.TalkingTo.Actor:GetActorLocation() + State.NPCFaceOffset
    local Between = Partner - Rider
    local Flat = Vector.new(Between.x, Between.y, 0)
    local Gap = Flat:Length()
    local Heading = Actor:GetActorTransform().Rotation:RotateVector(Forward)
    local Across = Gap > 0.05 and Flat:Normalized() or Vector.new(-Heading.y, Heading.x, 0):Normalized()
    -- Keep the rider on the left and favor a view of the front of the helmet.
    local Bias = 0.48 * (Heading.x * Across.x + Heading.y * Across.y)
    local CameraSide = (Vector.new(-Across.y, Across.x, 0) + Across * Bias):Normalized()
    local Focus = Rider + Between * 0.48 - Up * 0.10
    local Distance = math.max(1.65, Gap * 0.8 + 0.75, math.abs(Between.z) * 1.7 + 1.35)
    local Pose = State.DialogueCamera:GetActorTransform()
    Pose.Location = Focus + CameraSide * Distance + Up * 0.10
    local Aim = Focus - Pose.Location
    local Yaw = math.atan2(Aim.y, Aim.x)
    local Pitch = math.atan2(Aim.z, math.sqrt(Aim.x * Aim.x + Aim.y * Aim.y))
    Pose:SetRotator(Rotator.new(math.deg(Pitch), math.deg(Yaw), 0))
    State.DialogueCamera:SetActorTransform(Pose)
end

local function RestoreSpeaker()
    local Speech = State.Speech
    if Speech and Speech.Mesh:IsValid() then Speech.Mesh:SetComponentScale(RestScale) end
    State.Speech = nil
end

local function PlaySpeech(Line, NPC)
    RestoreSpeaker()
    if Line.File then
        if not Audio or not Audio.PlayWave(VoicePath .. Line.File) then return end
    elseif Audio then
        Audio.Stop()
    end
    local Mesh = Line.NPCSpeaking and NPC.Mesh or State.Rider
    State.Speech = { Mesh = Mesh, Elapsed = 0, Duration = Line.Duration }
end

local function UpdateSpeech(DeltaTime)
    local Speech = State.Speech
    if not Speech then return end

    Speech.Elapsed = Speech.Elapsed + DeltaTime
    if Speech.Elapsed >= Speech.Duration + 0.03 then
        RestoreSpeaker()
    elseif Speech.Elapsed < Speech.Duration and Speech.Mesh:IsValid() then
        local Phase = (Speech.Elapsed % Settings.SquashPeriod) / Settings.SquashPeriod
        local Pulse = math.sin(math.pi * Phase) ^ 2
        local Height = 1 - Settings.SquashAmount * Pulse
        local Width = 1 / math.sqrt(Height)
        Speech.Mesh:SetComponentScale(Vector.new(Width, Width, Height))
    end
end

local function ClearFollowup()
    State.Followup = nil
    State.ChaseCaption:SetText("")
    State.ChaseCaptionShadow:SetText("")
end

local function ShowFollowup(NPC, Index)
    local Line = NPC.Conversation.Followup[Index]
    State.Followup = { NPC = NPC, Index = Index }
    State.ChaseCaption:SetText(Line.Caption)
    State.ChaseCaptionShadow:SetText(Line.Caption)
    PlaySpeech(Line, NPC)
end

local function UpdateFollowup()
    local Followup = State.Followup
    if not Followup or State.Speech then return end
    if Followup.Index < #Followup.NPC.Conversation.Followup then
        ShowFollowup(Followup.NPC, Followup.Index + 1)
    else
        ClearFollowup()
    end
end

local function ShowDialogueLine(Index)
    State.DialogueLine = Index
    local NPC = State.TalkingTo
    local Lines = NPC.Conversation.Lines
    local Line = Lines[Index]
    State.Caption:SetText(Line.Caption)
    State.CaptionShadow:SetText(Line.Caption)
    State.DialogueHint:SetText(Index < #Lines and "[Space] 다음" or "[Space] 대화 끝내기")
    PlaySpeech(Line, NPC)
end

local function StartDialogue(NPC)
    ShowPrompt(nil)
    ClearFollowup()
    RestoreSpeaker()
    State.Movement:SetDriveInput(0, 1, 0)
    State.ExhaustGap = 0
    UpdateExhaust(0, false, 0)
    if Audio then Audio.Stop() end
    State.TalkingTo = NPC
    State.RiderFaceOffset = FaceCenter(State.Rider) - Actor:GetActorLocation()
    State.NPCFaceOffset = FaceCenter(NPC.Mesh) - NPC.Actor:GetActorLocation()
    UpdateDialogueCamera()
    assert(World.SetActiveCamera(State.DialogueCamera))
    ShowDialogueLine(1)
end

local function EndDialogue()
    State.DialogueLine = nil
    State.TalkingTo = nil
    State.Caption:SetText("")
    State.CaptionShadow:SetText("")
    State.DialogueHint:SetText("")
    RestoreSpeaker()
    if Audio then Audio.Stop() end
    if State.Camera:IsValid() then World.SetActiveCamera(State.Camera) end
end

function BeginPlay()
    State.Spawn = Actor:GetActorTransform()
    State.Movement = assert(Actor:GetComponentByClass("UVehicleMovementComponent2W"), "Missing Vehicle2W")
    State.SpringArm = Find("Inzikawa Spring Arm")
    State.Camera = Find("Inzikawa Follow Camera")
    State.Rider = assert(Actor:GetComponentByName("Inzikawa_Rider"))
    State.NPCs = {}
    for _, Conversation in ipairs(Conversations) do
        local NPC = World.FindActor(Conversation.ActorName)
        if NPC then
            table.insert(State.NPCs, {
                Actor = NPC,
                Mesh = assert(NPC:GetComponentByClass("UStaticMeshComponent")),
                Prompt = assert(NPC:GetComponentByName("Talk Prompt")),
                Conversation = Conversation,
            })
        end
    end
    State.DialogueCamera = Find("Inzikawa Dialogue Camera")
    State.Caption = assert(State.DialogueCamera:GetComponentByName("Dialogue Caption"))
    State.CaptionShadow = assert(State.DialogueCamera:GetComponentByName("Dialogue Caption Shadow"))
    State.DialogueHint = assert(State.DialogueCamera:GetComponentByName("Dialogue Hint"))
    State.ChaseCaption = assert(State.Camera:GetComponentByName("Chase Caption"))
    State.ChaseCaptionShadow = assert(State.Camera:GetComponentByName("Chase Caption Shadow"))
    State.Exhausts = {}
    if Component.SetParticleLODLevel then
        for _, Name in ipairs({ "Motorcycle Exhaust Left", "Motorcycle Exhaust Right" }) do
            local Exhaust = Actor:GetComponentByName(Name)
            if Exhaust then table.insert(State.Exhausts, Exhaust) end
        end
    end
    State.ExhaustTime = Settings.ExhaustInterval
    State.ExhaustGap = 0
    State.ExhaustClip = 1
    assert(World.SetActiveCamera(State.Camera))
    assert(Script:SetTickGroup(TickGroup.PostPhysics))
    Reset()
    UpdateSpringArm(0)
end

function Tick(DeltaTime)
    local Step = Clamp(DeltaTime, 0, 0.05)
    UpdateSpeech(DeltaTime)
    UpdateFollowup()
    if Input.WasPressed(Key.R) or Actor:GetActorLocation().z < Settings.ResetBelowZ then
        if State.DialogueLine then EndDialogue() end
        Reset()
    elseif State.DialogueLine then
        local NPC = State.TalkingTo
        State.Movement:SetDriveInput(0, 1, 0)
        if not NPC.Actor:IsValid() then
            EndDialogue()
        elseif Input.WasPressed(Key.Space) then
            if State.DialogueLine < #NPC.Conversation.Lines then
                ShowDialogueLine(State.DialogueLine + 1)
            else
                EndDialogue()
                if NPC.Conversation.Followup then ShowFollowup(NPC, 1) end
            end
        end
        if State.DialogueLine then
            UpdateDialogueCamera()
            return
        end
    elseif Step > 0 then
        local Nearby = FindNearbyNPC()
        ShowPrompt(Nearby)
        if Nearby and Input.WasPressed(Key.F) then
            StartDialogue(Nearby)
            return
        end
        local TravelSpeed, DirectionHeld = UpdateDriving()
        UpdateExhaust(TravelSpeed, DirectionHeld, DeltaTime)
    end
    UpdateSpringArm(Step)
end

function EndPlay()
    if State.DialogueLine then EndDialogue() end
    if State.Followup then ClearFollowup() end
    RestoreSpeaker()
    ShowPrompt(nil)
    UpdateExhaust(0, false, 0)
    if Audio then Audio.Stop() end
end
