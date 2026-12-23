import importlib.util
import json
from pathlib import Path
import re
import shutil
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("scene_build", ROOT / "sdk/tools/scene_build.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)
arcasset = compiler.arcasset


class SceneBuildTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.out = Path(work.name)
        self.game = shutil.copytree(ROOT / "sdk/examples/scene-run", self.out / "game")

    def change(self, name, edit):
        path = self.game / name
        data = json.loads(path.read_bytes())
        edit(data)
        path.write_text(json.dumps(data))

    def test_build_only_in_output(self):
        files = compiler.prepare(self.game, self.out)
        self.assertEqual([Path(p).name for p in files], ["scene_data.cpp", "menu.cpp", "play.cpp"])
        self.assertFalse(list(self.game.rglob("scene_data.*")))
        source = (self.out / "scene_data.cpp").read_text()
        self.assertIn('"marker"', source)
        self.assertNotIn(".json", source)
        compiler.prepare(self.game, self.out)
        self.assertEqual(source, (self.out / "scene_data.cpp").read_text())

    def test_visibility(self):
        path, hidden = "scenes/level.scene.json", r"\d,\d,\d,false\}"
        compiler.prepare(self.game, self.out)
        self.assertNotRegex((self.out / "scene_data.cpp").read_text(), hidden)
        # Everything under a hidden object is hidden, also what its prefab brings.
        self.change(path, lambda d: d["objects"].append(
            dict(id="under", name="Under", components=[], parent=d["objects"][0]["id"], prefab="pickup")))
        self.change(path, lambda d: d["objects"][0].update(visible=False))
        compiler.prepare(self.game, self.out)
        source = (self.out / "scene_data.cpp").read_text()
        self.assertEqual(len(re.findall(hidden, source)), 2)
        self.change(path, lambda d: d["objects"][0].update(visible=1))
        with self.assertRaisesRegex(ValueError, "invalid object"):
            compiler.prepare(self.game, self.out)

    def test_scenes_or_code(self):
        """A game is made of scenes or of its own code; with both the build says which file is in the way."""
        own = self.game / "main.cpp"
        own.write_text('// int game_main()\nextern "C" int32_t game_main(const ArcSystemApi *) { return 0; }\n')
        with self.assertRaisesRegex(ValueError, "not both, and main.cpp has game_main"):
            compiler.prepare(self.game, self.out)
        own.write_text("// int game_main() is made by the SDK\n")
        compiler.prepare(self.game, self.out)
        self.change("studio.json", lambda d: d.pop("runtime"))
        with self.assertRaisesRegex(ValueError, "studio.json"):
            compiler.prepare(self.game, self.out)
        (self.game / "studio.json").unlink()
        self.assertEqual(compiler.prepare(self.game, self.out), [])

    def test_typed_fields(self):
        for name, value in [("speed", True), ("speed", 2**31), ("enabled", 1), ("target", "title")]:
            with self.subTest(field=name), self.assertRaises(ValueError):
                path = self.game / "scenes/level.scene.json"
                original = path.read_bytes()
                try:
                    self.change("scenes/level.scene.json",
                                lambda d: d["objects"][0]["components"][1]["values"].update({name: value}))
                    compiler.prepare(self.game, self.out)
                finally:
                    path.write_bytes(original)

    def test_cycles_and_duplicate_keys(self):
        self.change("prefabs/pickup.prefab.json", lambda d: d["objects"][0].update(prefab="pickup"))
        with self.assertRaisesRegex(ValueError, "recursive prefab"):
            compiler.prepare(self.game, self.out)
        (self.game / "studio.json").write_text('{"schema":1,"schema":1}')
        with self.assertRaisesRegex(ValueError, "duplicate key"):
            compiler.prepare(self.game, self.out)

    def level(self, *components, **extra):
        """The level with one more object made of these components."""
        rows = [dict(id=f"new_{i}", **c) for i, c in enumerate(components)]
        self.change("scenes/level.scene.json", lambda d: d["objects"].append(
            dict(id="new", name="New", components=rows, **extra)))
        compiler.prepare(self.game, self.out)
        return (self.out / "scene_data.cpp").read_text()

    def fails(self, message, *components, **extra):
        path = self.game / "scenes/level.scene.json"
        original = path.read_bytes()
        try:
            with self.assertRaisesRegex(ValueError, message):
                self.level(*components, **extra)
        finally:
            path.write_bytes(original)

    def test_tiles(self):
        tiles = dict(type="Tiles", asset="prize", rows=["-1,0", "0"], solid=[0])
        source = self.level(dict(type="Position2D", x=8, y=0), tiles)
        self.assertIn("_map[] = {255,0,0,255};", source)
        self.assertRegex(source, r"_solid\[\] = \{1,0,")
        self.assertRegex(source, r'"level",objects_0,4,-1,\d+,\d+,')
        self.setUp()
        self.fails("does not have", dict(tiles, rows=["0,1"]))
        self.fails("empty tile layer", dict(tiles, rows=[]))
        self.fails("invalid tile row", dict(tiles, rows=["0,x"]))
        self.fails("invalid Tiles", dict(tiles, solid=[255]))
        self.fails("only one of", tiles, dict(type="Sprite", asset="prize"))

    def values(self, **values):
        self.change("studio.json", lambda d: d["runtime"].update(values=values))

    @staticmethod
    def event(when, *acts, **more):
        return dict(type="Event", when=when, do=list(acts), **more)

    def test_movement_and_floors(self):
        box = dict(type="Box", width=8, height=8, solid=False, tag="foe", touches="hero")
        body = dict(type="Body", speed_x=30, speed_y=0, gravity=600, fall=240, bounce=0, turn=True, ledges=True, face=True)
        path = dict(type="Path", x=40, y=0, time=1000, wait=0, way="back")
        source = self.level(box, body, self.event("wall", dict(do="remove")))
        self.assertIn("const Body body_0_3 = {30,0,600,240,0,true,true,true};", source)
        self.assertIn('&body_0_3,nullptr,events_0_3,nullptr,nullptr,"foe","hero",', source)
        self.setUp()
        self.fails("Body needs a Box", body)
        self.fails("only one of Body and Path", box, body, path)
        self.fails("invalid Path", dict(path, time=0))
        self.fails("invalid Box", dict(box, tag="two words"))
        self.setUp()
        self.assertIn("{40,0,1000,0,Way::Back}", self.level(dict(type="Box", width=16, height=4, solid=False, through=True), path))
        self.setUp()
        tiles = dict(type="Tiles", asset="prize", rows=["0"], solid=[], through=[0], changes=True)
        self.assertRegex(self.level(tiles), r"tiles_0_3_through,nullptr,0,true\}")
        self.setUp()
        self.fails("does not have", dict(tiles, moving=[dict(tile=0, count=2, ms=100)]))

    def test_events(self):
        self.values(coins=dict(start=0, save=True), lives=dict(start=3, save=False))
        box = dict(type="Box", width=8, height=8, solid=False)
        source = self.level(box, self.event("touch", dict(do="add", value="lives", amount=-1), dict(do="hide", who="other"),
                                            dict(do="disable", component="Box"), dict(do="call", who="object", object="hero", name="open"),
                                            tag="hero"),
                            self.event("number", dict(do="remove"), value="coins", amount=5),
                            self.event("button", dict(do="show"), button="b", value="lives", test="less", amount=2))
        self.assertIn('{Do::Add,Who::Self,-1,-1,1,0,nullptr},{Do::Hide,Who::Other,-1,0,0,0,nullptr},{Do::Disable,Who::Self,-1,Box_,0,0,nullptr},'
                      '{Do::Call,Who::Object,0,0,0,0,"open"}', source)
        self.assertIn('{On::Touch,4,Test::Least,-1,1,1000,0,"hero",acts_0_3_0}', source)
        self.assertIn("{On::Number,1,Test::Least,0,5,1000,0,nullptr,", source)
        self.assertIn("{On::Button,1,Test::Less,1,2,1000,ARC_BTN_B,nullptr,", source)
        self.assertIn('names[] = {{"coins",0,true},{"lives",3,false}};', source)
        self.setUp()
        remove = dict(do="remove")
        for message, *parts in (
                ("unknown value", self.event("start", dict(do="add", value="none"))), ("add needs value", self.event("start", dict(do="add"))),
                ("invalid Event", self.event("later", remove)), ("invalid Event", self.event("start")),
                ("invalid Event", self.event("number", remove)), ("invalid Event", self.event("button", remove)),
                ("needs a Box", self.event("touch", remove)), ("needs a Button", self.event("press", remove)),
                ("needs a Body", self.event("wall", remove)), ("only a touch", self.event("start", dict(remove, who="other"))),
                ("needs an object", self.event("start", dict(remove, who="object"))),
                ("unknown object", self.event("start", dict(remove, who="object", object="nobody"))),
                ("has no Body", self.event("start", dict(do="enable", component="Body"))),
                ("has no Particles", self.event("start", dict(do="burst"))), ("has no Camera", self.event("start", dict(do="camera"))),
                ("has no Script", self.event("start", dict(do="call", name="open"))), ("invalid action", self.event("start", dict(do="fly")))):
            self.fails(message, *parts)
        self.values(coins=dict(start=0))
        self.fails("invalid value coins")

    def test_scripts_and_what_is_off(self):
        menu, play = dict(type="Script", source="scripts/menu.cpp", values=dict(play=None)), \
            dict(type="Script", source="scripts/play.cpp", values=dict(speed=1, enabled=True, target="goal"), enabled=False)
        source = self.level(menu, play, dict(type="Sprite", asset="prize", enabled=False))
        self.assertIn("Script scripts_0_3[] = {{&game_scripts::Menu,fields_0_3_0,1},{&game_scripts::Player,fields_0_3_1,3}};", source)
        self.assertIn(",2,0,true,1u<<17|Look_,0,false}", source)
        self.setUp()
        self.fails("the same script twice", menu, menu)
        self.fails("invalid Sprite", dict(type="Sprite", asset="prize", enabled=1))

    def test_cameras(self):
        eye = dict(type="Camera", object="hero", smooth=100)
        self.assertRegex(self.level(eye), r'"level",objects_0,4,3,0,0,')
        self.change("scenes/level.scene.json", lambda d: d["objects"].append(
            dict(id="map", name="Map", components=[dict(id="map_eye", type="Camera", object=None, first=True)])))
        compiler.prepare(self.game, self.out)
        source = (self.out / "scene_data.cpp").read_text()
        self.assertRegex(source, r'"level",objects_0,5,4,0,0,')
        self.assertIn("Camera camera_0_4 = {-1,0,0,0};", source)
        self.change("scenes/level.scene.json", lambda d: d["objects"][-2]["components"][0].update(first=True))
        with self.assertRaisesRegex(ValueError, "only one camera is the first"):
            compiler.prepare(self.game, self.out)

    def test_places_in_other_scenes(self):
        self.change("studio.json", lambda d: d["runtime"]["scripts"]["scripts/menu.cpp"]["fields"].update(play="spot"))
        self.change("scenes/menu.scene.json", lambda d: d["objects"][0]["components"][0]["values"].update(play="goal"))
        compiler.prepare(self.game, self.out)
        source = (self.out / "scene_data.cpp").read_text()
        self.assertIn('const Spot spot_0 = {"level","goal"};', source)
        self.assertIn('{"play",0,Kind::Spot,&spot_0}', source)
        self.change("scenes/menu.scene.json", lambda d: d["objects"][0]["components"][0]["values"].update(play="nobody"))
        with self.assertRaisesRegex(ValueError, "unknown object nobody"):
            compiler.prepare(self.game, self.out)

    def test_spawned_prefabs(self):
        born = self.event("every", dict(do="spawn", prefab="pickup", x=4), time=500)
        self.change("studio.json", lambda d: d["runtime"].pop("spare"))
        # It makes copies of itself, too.
        self.change("prefabs/pickup.prefab.json", lambda d: d["objects"][0]["components"].extend([
            dict(born, id="more"), dict(id="dust", type="Particles", always=False, count=1, life=100, speed=1, direction=0,
                                        spread=0, gravity=0, size=1, color=1)]))
        source = self.level(born)
        self.assertIn("extern const Definition made_0;", source)
        self.assertEqual(source.count("{Do::Spawn,Who::Self,-1,0,4,0,&made_0}"), 2 + source.count("marker"))
        self.assertIn("World world{levels,2,16};", source)
        self.assertNotIn("0,0,0,0,false,0,0,false}", source)  # every scene has room for the dust
        self.setUp()
        self.fails("unknown prefab", self.event("start", dict(do="spawn", prefab="nobody")))
        self.change("prefabs/pickup.prefab.json", lambda d: d["objects"].append(dict(id="two", name="Two", components=[])))
        self.fails("one object", born)

    def test_animation(self):
        clip = dict(name="still", asset="prize", frames=[0], ms=100, loop=True, when="still", next=None, sound=None)
        source = self.level(dict(type="Animation", clips=[clip, dict(clip, name="hit", loop=False, when=None, next="still")]))
        self.assertIn('{"hit",&badge,&badge,clips_0_3_1,1,100,false,When::Never,0,nullptr}', source)
        self.setUp()
        self.fails("does not have", dict(type="Animation", clips=[dict(clip, frames=[1])]))
        self.fails("invalid Animation", dict(type="Animation", clips=[clip, clip]))
        self.fails("invalid Animation", dict(type="Animation", clips=[dict(clip, next="gone")]))
        self.fails("expected sample", dict(type="Animation", clips=[dict(clip, sound="prize")]))

    def test_sound(self):
        beep = dict(do="play", asset="beep")
        # fails() and level() bind no sounds, so only the checks of the shape are reached here.
        for bad in (dict(volume=16), dict(pan=-101), dict(repeat=1)):
            self.fails("invalid play", self.event("start", dict(beep, **bad)))
        self.fails("unknown asset beep", self.event("start", beep))

    def test_graphics(self):
        layer = dict(type="Layer", order=-2, move_x=50, move_y=0, repeat_x=True, repeat_y=False)
        shape = dict(type="Shape", form="line-up", width=20, height=4, fill=False, color=3, mono=7)
        smoke = dict(type="Particles", always=True, count=10, life=400, speed=30, direction=90, spread=40, gravity=-20,
                     size=2, color=6)
        fade = dict(type="Fade", style="blinds", time=300, color=1)
        source = self.level(layer, shape, smoke, dict(smoke, always=False), dict(type="Background", color=12, mono=1), fade)
        self.assertRegex(source, r"Layer \w+ = \{-2,50,0,true,false\}")
        self.assertRegex(source, r"Shape \w+ = \{Form::Rise,false,3,7,20,4\}")
        self.assertIn("{true,10,2,6,400,30,90,40,-20},{false,", source)
        self.assertIn(",0,0,12,1,true,300,1,true}", source)
        self.setUp()
        for wrong in (dict(layer, move_x=101), dict(shape, form="star"), dict(smoke, count=65), dict(fade, time=0)):
            self.fails("invalid " + wrong["type"], wrong)
        self.fails("only one of", shape, dict(type="Sprite", asset="prize"))
        self.fails("a frame the sprite", dict(type="Sprite", asset="prize", frame=9))
        self.assertIn(",true,0,0,true}", self.level(dict(type="Sprite", asset="prize", flip=True)))

    def test_screen(self):
        text = dict(type="Text", text="x \"{}\"", strings=None, color=7, align="center", object="hero")
        screen = dict(type="Screen", anchor="bottom")
        source = self.level(screen, text, dict(type="Button", target="menu", first=True),
                            dict(type="Box", width=20, height=9, solid=False))
        self.assertIn('{"x \\"{}\\"",nullptr,0,7,1,0}', source)
        self.assertIn("20,9,0,8,true}", source)
        self.assertIn("ARCLET_MARK_BUTTONS(ARC_BTN_DOWN);", source)
        self.setUp()
        self.fails("invalid Text", dict(text, align="middle"))
        self.fails("invalid Screen", dict(type="Screen", anchor="middle"))

    def test_field_assets(self):
        self.change("studio.json", lambda d: d["runtime"]["scripts"]["scripts/menu.cpp"].update(
            fields={"picture": "sprite", "beep": "sound", "after": "scene"}))
        values = {"picture": "prize", "beep": None, "after": "level"}
        self.change("scenes/menu.scene.json", lambda d: d["objects"][0]["components"][0].update(values=values))
        compiler.prepare(self.game, self.out)
        source = (self.out / "scene_data.cpp").read_text()
        self.assertIn('{"picture",0,Kind::Sprite,&badge,&badge},{"beep",0,Kind::Sound},{"after",0,Kind::Scene,"level"}', source)
        self.change("scenes/menu.scene.json", lambda d: d["objects"][0]["components"][0]["values"].update(beep="prize"))
        with self.assertRaisesRegex(ValueError, "expected sample"):
            compiler.prepare(self.game, self.out)

    def test_prefab_overrides(self):
        self.change("prefabs/pickup.prefab.json", lambda d: d["objects"][0]["components"].append(
            dict(id="size", type="Box", width=4, height=4, solid=False)))
        source = self.level(prefab="pickup", overrides={"size": {"width": 30}})
        self.assertIn(",30,4,", source)
        self.assertIn(",4,4,", source)  # the other instance keeps the prefab's value
        self.setUp()
        self.fails("override of a component", prefab="pickup", overrides={"gone": {"width": 30}})
        self.fails("invalid object", overrides={})

    def test_instance(self):
        # The instance is the first object of the prefab; a link to it reaches that object.
        self.change("prefabs/pickup.prefab.json", lambda d: d["objects"].extend([
            dict(id="watch", name="Watch", components=[
                dict(id="watch_label", type="Text", text="{}", strings=None, color=7, align="left",
                     object=d["objects"][0]["id"])])]))
        source = self.level(dict(type="Camera", object="new"), prefab="pickup")
        self.assertIn('{"{}",nullptr,0,7,0,4}', source)
        self.assertRegex(source, r'"level",objects_0,\d,4,0,0,')
        self.setUp()
        self.change("prefabs/pickup.prefab.json", lambda d: d["objects"].append(
            dict(id="watch", name="Watch", components=[
                dict(id="watch_label", type="Text", text="{}", strings=None, color=7, align="left", object=None)])))
        source = self.level(prefab="pickup", overrides={"watch_label": {"object": "hero"}})
        self.assertIn('{"{}",nullptr,0,7,0,0}', source)

class SpaceBuildTest(unittest.TestCase):
    """Scenes in 3D: models, their colours, places inside places and what the build refuses."""
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.out = Path(work.name)
        self.game = self.out / "game"
        for name in ("scenes", "prefabs", "assets"):
            (self.game / name).mkdir(parents=True)
        # A square of 2 seen from +Z in an editor, as one face of four corners.
        (self.game / "assets/square.obj").write_text(
            "o Square\nv -1 0 0\nv 1 0 0\nv 1 2 0\nv -1 2 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nusemtl Red\nf 1/1 2/2 3/3 4/4\n")
        self.entry = dict(type="model", name="square", file="assets/square.obj", scale=10,
                          materials=dict(Red=dict(color="#ff0000")))
        self.write("assets.json", [self.entry])
        self.write("game.json", dict(display=["color"], requires=dict(features=["3d"])))
        self.write("studio.json", dict(schema=1, start="room", assets=dict(square_art="square"), runtime=dict(scripts={})))
        self.objects = [
            self.thing("eye", self.place("eye", z=-50), dict(id="eye_camera", type="Camera3D", object="arm", turn=False, smooth=0, horizon=60)),
            self.thing("arm", self.place("arm", x=100, yaw=90)),
            self.thing("hand", self.place("hand", z=20, yaw=10), self.model("hand", 50), parent="arm")]

    @staticmethod
    def thing(ident, *components, **more):
        return dict(id=ident, name=ident, components=list(components), **more)

    @staticmethod
    def place(ident, **values):
        return dict(dict(id=ident + "_at", type="Position3D", x=0, y=0, z=0, yaw=0, pitch=0, roll=0), **values)

    @staticmethod
    def model(ident, scale=100):
        return dict(id=ident + "_look", type="Model", asset="square_art", scale=scale, shadow=True)

    def write(self, name, value):
        (self.game / name).write_text(json.dumps(value))

    def compile(self):
        self.write("scenes/room.scene.json", dict(schema=1, id="room", name="Room", objects=self.objects))
        compiler.prepare(self.game, self.out)
        return (self.out / "scene_data.cpp").read_text()

    def test_places_and_sizes(self):
        source = self.compile()
        # The hand is 20 ahead of an arm that looks to the right, and turned with it.
        self.assertIn("{{120,0,0,100,0,0,{}},&square_at50,", source)
        self.assertIn("square_at50_vertices[] = {{{5,0,0}", source)  # half of 10, mirrored to the left-handed space
        self.assertIn("arc::openCanvas(160,120,160,120", source)
        self.assertIn("space3::engine", source)
        self.assertIn("model_palette", source)

    def test_flat_games_stay_as_they_were(self):
        shutil.copytree(ROOT / "sdk/examples/scene-run", self.out / "flat")
        compiler.prepare(self.out / "flat", self.out)
        self.assertNotIn("space3", (self.out / "scene_data.cpp").read_text())

    def test_turns(self):
        """nested() is the product of the turns, also for ones about all axes."""
        def times(a, b):
            return [[sum(b[i][j] * a[j][k] for j in range(3)) for k in range(3)] for i in range(3)]
        for outer, inner in (((30, 20, 10), (40, -30, 50)), ((200, -80, 5), (-90, 45, 170)), ((0, 90, 0), (10, 0, 20))):
            *_, yaw, pitch, roll = compiler.nested((0, 0, 0, *outer), (0, 0, 0, *inner))
            wanted = times(compiler.rotation(*outer), compiler.rotation(*inner))
            for row, right in zip(compiler.rotation(yaw, pitch, roll), wanted):
                for a, b in zip(row, right):
                    self.assertAlmostEqual(a, b, delta=.05)

    def test_refused(self):
        def flat(o):
            o[1]["components"].append(dict(id="arm_box", type="Box", width=4, height=4, solid=False, through=False, tag="", touches=""))
        cases = [(flat, "cannot have Box"), (lambda o: o.pop(0), "needs a Camera3D"),
                 (lambda o: o[2].pop("parent") and o[2]["components"].pop(0), "needs a Position3D"),
                 (lambda o: (o[0]["components"][1].update(first=True),
                            o.append(self.thing("eye2", self.place("eye2"), dict(o[0]["components"][1], id="eye2_camera")))), "only one camera"),
                 (lambda o: o[1]["components"][0].update(x=40000), "Position3D")]
        original = json.dumps(self.objects)
        for change, message in cases:
            self.objects = json.loads(original)
            change(self.objects)
            with self.subTest(message), self.assertRaisesRegex(ValueError, message):
                self.compile()
        self.objects = json.loads(original)
        self.write("game.json", dict(display=["color", "mono"], requires=dict(features=["3d"])))
        with self.assertRaisesRegex(ValueError, "3D scenes needs"):
            self.compile()

    def test_model_asset(self):
        out = self.out / "assets.h"
        arcasset.build(str(self.game), str(out))
        text = out.read_text()
        self.assertIn("const arc::r3d::Model square = ", text)
        self.assertIn("4, 2, 1};", text)  # four corners, two triangles, one material
        self.assertIn("{0xf800,1,0,0,255,", text)
        palette = text.split("model_palette[] = {")[1].split("}")[0].split(",")
        self.assertEqual(len(palette), 256)
        self.assertEqual(palette[:2], ["0x0", "0x194a"])  # the usual sixteen come first
        self.assertIn("0xf800", palette[16:])
        first = text
        arcasset.build(str(self.game), str(out))
        self.assertEqual(out.read_text(), first)
        for bad, message in ((dict(shading="shiny"), "shading is one of"), (dict(color="red"), "#rrggbb"),
                             (dict(texture="wood"), "no texture wood"), (dict(colour="#ffffff"), "expected only")):
            self.write("assets.json", [dict(self.entry, materials=dict(Red=bad))])
            with self.subTest(message), self.assertRaises(SystemExit) as error:
                arcasset.build(str(self.game), str(out))
            self.assertIn(message, str(error.exception))
