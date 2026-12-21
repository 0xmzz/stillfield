from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "LakeActivity.java").read_text(encoding="utf-8")


def method(name: str, next_name: str) -> str:
    start = SOURCE.index(name)
    end = SOURCE.index(next_name, start)
    return SOURCE[start:end]


def test_age_gate_is_one_shot_and_closes():
    assert SOURCE.count("new AgeAccess(this,this::onAgeAccess)") == 1
    assert SOURCE.count("ageAccess.start()") == 1
    assert SOURCE.count("ageAccess.close()") == 1


def test_services_are_deferred_until_allow_callback():
    create = method("@Override public void onCreate", "    private void failed")
    callback = method("private void onAgeAccess", "    /** Ambient is")
    assert "new MicPolicy" not in create
    assert "new HeartLink" not in create
    assert "prepareEngine()" not in create
    assert "new MicPolicy" in callback
    assert "new HeartLink" in callback
    assert "prepareEngine()" in callback


def test_ambient_mode_has_no_capture_or_interaction_entry_points():
    ambient = method("private void startAmbient", "    // Private foreground")
    assert "requestPermissions" not in ambient
    assert "window.engine" not in ambient
    assert "paintXR(null,false,false" in ambient
    for name in ("private void startWhenWorn", "private void setup",
                 "private void startSkies", "private void start(",
                 "private void act"):
        section = SOURCE[SOURCE.index(name):]
        assert "ambientOnly" in section[:420]


def test_external_intents_and_permission_results_are_closed_in_ambient():
    invite = method("private void inviteCheck", "@Override protected void onNewIntent")
    permissions = method("@Override public void onRequestPermissionsResult",
                         "    private void resumeGrant")
    assert "ambientOnly||!ageResolved" in invite
    assert "if(ambientOnly||!ageResolved)return" in permissions
    assert "if(!ambientOnly&&ageResolved)inviteCheck(intent)" in SOURCE
