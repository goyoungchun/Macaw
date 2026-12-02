local GoalNames = { "Patrol 01", "Patrol 02", "Patrol 03" }
local ArrivalPause = 0.6
local RetryPause = 0.4

local PathFollowing = nil
local GoalIndex = 1
local RemainingPause = 0
local IsMoving = false

local function SelectNextGoal(Pause)
    GoalIndex = GoalIndex % #GoalNames + 1
    RemainingPause = Pause
    IsMoving = false
end

function BeginPlay()
    PathFollowing = assert(Actor:GetComponentByClass("UPathFollowingComponent"))
    PathFollowing:CancelPathMove()
end

function Tick(DeltaTime)
    if IsMoving then
        local Status = PathFollowing:AdvancePathMove(DeltaTime)
        if Status == PathFollowingStatus.Moving then
            return
        end

        SelectNextGoal(Status == PathFollowingStatus.Arrived and ArrivalPause or RetryPause)
        return
    end

    RemainingPause = RemainingPause - DeltaTime
    if RemainingPause > 0 then
        return
    end

    local Destination = World.FindActor(GoalNames[GoalIndex])
    if Destination and PathFollowing:RequestPathMove(Destination.Location) then
        IsMoving = true
    else
        SelectNextGoal(RetryPause)
    end
end

function EndPlay()
    if PathFollowing and PathFollowing:IsValid() then
        PathFollowing:CancelPathMove()
    end
end
