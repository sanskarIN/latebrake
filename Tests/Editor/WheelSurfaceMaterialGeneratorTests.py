"""Mocked API contract: tests control flow, not Unreal shader compilation."""
import importlib.util
from pathlib import Path
from types import SimpleNamespace
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('wheelgen', ROOT / 'Tools/Editor/create_wheel_surface_material.py')
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)

class Node:
    def __init__(self): self.properties = {}
    def set_editor_property(self, key, value): self.properties[key] = value

class Material(Node): pass

class FakeEngine:
    def __init__(self, existing=None, reject=None):
        self.existing = existing
        self.reject = reject
        self.created = 0
        self.saved = 0
        self.compiled = 0
        self.nodes = []
        self.connections = []
        self.messages = []
        self.Material = Material
        self.MaterialFactoryNew = object
        self.MaterialExpressionVectorParameter = 'vector'
        self.MaterialExpressionScalarParameter = 'scalar'
        self.LinearColor = lambda *values: values
        self.BlendMode = SimpleNamespace(BLEND_OPAQUE='opaque')
        self.MaterialProperty = SimpleNamespace(MP_BASE_COLOR='base', MP_METALLIC='metal', MP_ROUGHNESS='rough', MP_SPECULAR='spec')
        self.EditorAssetLibrary = SimpleNamespace(
            does_asset_exist=lambda _: self.existing is not None,
            load_asset=lambda _: self.existing,
            does_directory_exist=lambda _: False,
            make_directory=lambda _: reject != 'directory',
            save_loaded_asset=self.save)
        self.AssetToolsHelpers = SimpleNamespace(get_asset_tools=lambda: SimpleNamespace(create_asset=self.create))
        self.MaterialEditingLibrary = SimpleNamespace(create_material_expression=self.node,
            connect_material_property=self.connect, recompile_material=self.compile)
        self.log = self.messages.append
        self.log_warning = self.messages.append
    def create(self, name, path, kind, factory):
        self.created += 1
        return None if self.reject == 'factory' else Material()
    def node(self, material, kind, x, y):
        if self.reject == 'node': return None
        node = Node()
        self.nodes.append((kind, node))
        return node
    def connect(self, node, output, prop):
        self.connections.append((node.properties['parameter_name'], prop))
        return self.reject != 'connection'
    def compile(self, material): self.compiled += 1
    def save(self, material, **kwargs):
        self.saved += 1
        return self.reject != 'save'

class WheelSurfaceMaterialGeneratorTests(unittest.TestCase):
    def test_all_four_connections_and_save(self):
        ue = FakeEngine()
        material = gen.create_material(ue)
        self.assertEqual(material.properties, {'blend_mode': 'opaque', 'two_sided': False})
        self.assertEqual(ue.connections, [('Color','base'),('Metallic','metal'),('Roughness','rough'),('Specular','spec')])
        self.assertEqual([n[0] for n in ue.nodes], ['vector','scalar','scalar','scalar'])
        self.assertEqual((ue.created, ue.compiled, ue.saved), (1,1,1))
    def test_existing_material_never_mutated(self):
        existing = Material()
        ue = FakeEngine(existing=existing)
        self.assertIs(gen.create_material(ue), existing)
        self.assertEqual((ue.created, ue.compiled, ue.saved), (0,0,0))
        self.assertEqual(existing.properties, {})
    def test_wrong_existing_type_rejected(self):
        ue = FakeEngine(existing=object())
        with self.assertRaises(RuntimeError): gen.create_material(ue)
        self.assertEqual(ue.created,0)
    def test_failures_not_reported_as_success(self):
        for failure in ('directory','factory','node','connection','save'):
            with self.subTest(failure=failure):
                ue = FakeEngine(reject=failure)
                with self.assertRaises(RuntimeError): gen.create_material(ue)
                self.assertEqual(ue.messages, [])
                if failure != 'save': self.assertEqual(ue.saved, 0)

if __name__ == '__main__': unittest.main()
