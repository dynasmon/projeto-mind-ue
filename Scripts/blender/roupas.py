"""A camisa e a calça do herói em alta: o mesmo corte, vestido no corpo por simulação de tecido, com as dobras na malha e no relevo.

    blender -b --factory-startup -P Scripts/blender/roupas.py -- simular vestir botas

`simular` guarda o caimento em <acervo>/feito/personagens/caimento (uns dois minutos por peça); `vestir` tira dele as peças do jogo e o mapa das duas; `botas` repinta as botas."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils.bvhtree import BVHTree

from heroi import ORIGINAL, PECAS, Glb
from mapas import *
from oficina import *
from ruido import *

FONTE = f"{os.environ['MIND_REFERENCIA']}/fontes/hero/stage2.blend"
ANTES = f"{os.environ['MIND_REFERENCIA']}/godot/assets/hero/tex"
DEPOIS = f"{FEITO}/texturas/hero"
CAIMENTO = f"{FEITO}/personagens/caimento"
# quanto de pano sobra no comprimento e na largura, rigidez para dobrar, quadros de queda
PANOS = {"shirt": (.13, .035, 3., 60), "trousers": (.13, .030, 5., 56)}


def trazer(*nomes):
    with bpy.data.libraries.load(FONTE) as (_, para):
        para.objects = list(nomes)
    for o in para.objects:
        bpy.context.scene.collection.objects.link(o)
        o.parent = None
        for m in list(o.modifiers):
            o.modifiers.remove(m)
        o.data.materials.clear()
    return para.objects


def presos(nome, P):
    """O que não se mexe: gola, punhos e a barra por dentro da calça; o cós e a boca da calça por dentro da bota."""
    x, y, z = P.T
    if nome == "shirt":
        punho = suave(np.abs(x) * .80 - z * .60, .80 * .545 - .60 * 1.115, .80 * .560 - .60 * 1.095)
        gola = np.maximum(suave(z, 1.545, 1.575), suave(z, 1.485, 1.515) * (y < -.03)) * suave(-np.abs(x), -.135, -.105)
        barra = suave(-z, -1.075, -1.045) * (np.abs(x) < .26)
        ombro = suave(z, 1.505, 1.545) * suave(-np.abs(np.abs(x) - .16), -.06, -.02) * .25
        botoes = monte(x, .012) * (y < -.02) * suave(z, 1.05, 1.10) * .10
        return np.clip(np.maximum.reduce([punho, gola, barra, ombro, botoes]), 0, 1)
    cos = suave(z, 1.040, 1.066)
    boca = suave(-z, -.30, -.25)
    return np.clip(np.maximum(cos, boca), 0, 1)


def folgado(nome, P, comprido, largo):
    """O molde do pano: a peça esticada ao longo do braço, do tronco e da perna, e um pouco na largura."""
    Q = P.copy()
    if nome == "shirt":
        for s in (1, -1):
            ombro, punho = np.array([s * .175, -.02, 1.505]), np.array([s * .548, -.235, 1.105])
            e = (punho - ombro) / np.linalg.norm(punho - ombro)
            t = np.maximum((P - ombro) @ e, 0) * suave(P[:, 0] * s, .15, .21)
            fora = P - ombro - ((P - ombro) @ e)[:, None] * e
            k = suave(P[:, 0] * s, .15, .21)[:, None]
            Q += (t * comprido)[:, None] * e + fora * k * largo
        tronco = 1 - suave(np.abs(P[:, 0]), .15, .21)
        Q[:, 2] += (P[:, 2] - 1.06) * comprido * tronco * (P[:, 2] > 1.06)
        Q[:, :2] += (P[:, :2] - np.array([0, -.04])) * (largo * .35 * tronco)[:, None]
    else:
        Q[:, 2] -= (1.05 - P[:, 2]) * comprido
        perna = suave(-P[:, 2], -.90, -.82)
        centro = np.stack([np.where(P[:, 0] > 0, .11, -.11) * (1 + (.9 - P[:, 2]) * .55), np.full(len(P), -.04)], 1)
        Q[:, :2] += np.where(perna[:, None] > .5, P[:, :2] - centro, P[:, :2] - np.array([0, -.04])) * largo
    return Q


def simular(nome, dobra=None, sufixo=""):
    limpar()
    o, corpo = trazer(nome, "body")
    comprido, largo, dobra_, quadros = PANOS[nome]
    dobra = float(dobra or dobra_)
    P = vetor(o.data.vertices, "co", 3).astype(float)
    m = o.modifiers.new("dividir", "SUBSURF")
    m.levels = m.render_levels = 1
    m.boundary_smooth = "PRESERVE_CORNERS"
    aplicar(o)
    log(nome, "malha de simulação", len(o.data.vertices), "pontos; caixa", P.min(0).round(3), P.max(0).round(3))
    P = vetor(o.data.vertices, "co", 3).astype(float)
    # um empurrão irregular: sem ele o pano não sabe para que lado dobrar
    N = vetor(o.data.vertices, "normal", 3).astype(float)
    preso = presos(nome, P)
    P += N * (fbm(P, 15, 3, 2) * .0035 * (1 - preso))[:, None]
    o.shape_key_add(name="corpo")
    k = o.shape_key_add(name="molde")
    o.data.vertices.foreach_set("co", P.astype(np.float32).ravel())
    o.data.shape_keys.key_blocks["corpo"].data.foreach_set("co", P.astype(np.float32).ravel())
    k.data.foreach_set("co", folgado(nome, P, comprido, largo).astype(np.float32).ravel())
    k.value = 0
    g = o.vertex_groups.new(name="preso")
    for q in np.unique((preso * 20).round()):
        if q > 0:
            g.add(np.nonzero((preso * 20).round() == q)[0].tolist(), float(q / 20), "REPLACE")
    c = corpo.modifiers.new("corpo", "COLLISION")
    corpo.collision.thickness_outer, corpo.collision.cloth_friction, corpo.collision.damping = .004, 6., .8
    c = o.modifiers.new("pano", "CLOTH")
    s = c.settings
    s.quality, s.mass, s.air_damping = 8, .25, 1.
    s.tension_stiffness = s.compression_stiffness = 14
    s.shear_stiffness, s.bending_stiffness, s.bending_damping = 5, dobra, .6
    s.tension_damping = s.compression_damping = s.shear_damping = 6
    s.vertex_group_mass, s.pin_stiffness = "preso", 2.
    s.rest_shape_key = k
    s.effector_weights.gravity = .55
    c.collision_settings.distance_min, c.collision_settings.collision_quality = .003, 3
    c.collision_settings.use_self_collision = True
    c.collision_settings.self_distance_min, c.collision_settings.self_friction = .002, 3
    c.point_cache.frame_start, c.point_cache.frame_end = 1, quadros
    sc = bpy.context.scene
    sc.frame_start, sc.frame_end = 1, quadros
    for q in range(1, quadros + 1):
        sc.frame_set(q)
        if q % 10 == 0:
            log(nome, "quadro", q)
    e = o.evaluated_get(bpy.context.evaluated_depsgraph_get())
    fim = vetor(e.data.vertices, "co", 3).astype(float)
    log(nome, "andou em média", round(float(np.linalg.norm(fim - P, axis=1).mean()) * 1000, 1), "mm, no máximo", round(float(np.linalg.norm(fim - P, axis=1).max()) * 1000, 1))
    o.modifiers.clear()
    o.shape_key_clear()
    o.data.vertices.foreach_set("co", fim.astype(np.float32).ravel())
    os.makedirs(CAIMENTO, exist_ok=True)
    bpy.data.objects.remove(corpo)
    bpy.ops.wm.save_as_mainfile(filepath=f"{CAIMENTO}/{nome}{sufixo}.blend", compress=True)


def vizinhanca(E, n, v, vezes=1):
    """Média dos vizinhos de cada ponto."""
    c = np.bincount(E.ravel(), minlength=n).astype(float)[:, None]
    for _ in range(vezes):
        s = np.zeros_like(v)
        np.add.at(s, E[:, 0], v[E[:, 1]])
        np.add.at(s, E[:, 1], v[E[:, 0]])
        v = s / c
    return v


# a vista da camisa: o meio dela em cada altura, a meia largura e a altura de cada botão com a posição dele de lado
VISTA = (lambda z: .0037 + (z - 1.405) * .0343, .0119)
BOTOES = ((-.0168, 1.4894), (.0022, 1.4049), (.0003, 1.3198), (-.0017, 1.2347), (-.0052, 1.1456), (-.0092, 1.0981))


def assentar(o, bruta):
    """Da simulação ficam as dobras largas; o franzido miúdo, a vista, os punhos e a gola voltam ao corte. Devolve quanto cada ponto ficou no corte."""
    m = bruta.modifiers.new("dividir", "SUBSURF")
    m.levels, m.boundary_smooth = 1, "PRESERVE_CORNERS"
    aplicar(bruta)
    base, fim = (vetor(q.data.vertices, "co", 3).astype(float) for q in (bruta, o))
    E = vetor(o.data.edges, "vertices", 2, np.int32)
    andou = fim - base
    largo = vizinhanca(E, len(base), andou, 6)
    x, y, z = base.T
    no_corte = np.maximum.reduce([
        (1 - suave(np.abs(x - VISTA[0](z)), .022, .080)) * suave(-y, .01, .04) * suave(-z, -1.58, -1.50),
        suave(np.abs(x) * .80 - z * .60, .80 * .485 - .60 * 1.175, .80 * .545 - .60 * 1.110),
        suave(z, 1.500, 1.555)])
    # o decote abre: ali a vista não segura nada
    fim = base + (largo + .35 * (andou - largo)) * (1 - no_corte)[:, None]
    o.data.vertices.foreach_set("co", fim.astype(np.float32).ravel())
    o.data.update()
    log(o.name, "no corte", f"{(no_corte > .5).mean():.0%}")
    return no_corte


def botoes(P, N, W, lugar):
    """Seis botões de quatro furos, presos aos ossos do pano embaixo de cada um. `lugar`: canto e lado do pedaço do mapa onde o botão está pintado."""
    perfil = ((0, .0011), (.0026, .0011), (.0034, .0020), (.0048, .0020), (.0056, .0012), (.0056, -.0006))
    G = 14
    V_, N_, U_, W_, F_ = [], [], [], [], []
    for bx, bz in BOTOES:
        frente = np.nonzero((P[:, 1] < -.02) & (np.abs(P[:, 0] - bx) < .03) & (np.abs(P[:, 2] - bz) < .03))[0]
        k = frente[np.argmin(np.hypot(P[frente, 0] - bx, P[frente, 2] - bz))]
        perto = frente[np.hypot(P[frente, 0] - bx, P[frente, 2] - bz) < .012]
        n = N[perto].mean(0)
        n /= np.linalg.norm(n)
        c = P[k] + n * (((P[perto] - P[k]) @ n).max() + .0002)
        c += np.array([bx - c[0], 0, bz - c[2]]) - n * n[[0, 2]].dot([bx - c[0], bz - c[2]])
        s = np.cross([0, 0, 1.], n)
        s /= np.linalg.norm(s)
        t = np.cross(n, s)
        ini = sum(map(len, V_))
        g = np.arange(G) / G * 2 * np.pi
        for i, (r, h) in enumerate(perfil):
            d = np.cos(g)[:, None] * s + np.sin(g)[:, None] * t
            a, b = perfil[max(i - 1, 0)], perfil[min(i + 1, len(perfil) - 1)]
            q = np.array([-(b[1] - a[1]), b[0] - a[0]])
            q /= np.linalg.norm(q)
            V_.append(c + d * r + n * h)
            N_.append(d * q[0] + n * q[1])
            U_.append(lugar[0] + lugar[1] * (.5 + np.stack([np.cos(g), -np.sin(g)], 1) * min(r / .0056, .97) * .48))
            W_.append(np.repeat(W[k][None], G, 0))
            if i:
                j, m = np.arange(G), (np.arange(G) + 1) % G
                p0, p1 = ini + (i - 1) * G, ini + i * G
                F_ += [np.stack([p0 + j, p1 + j, p1 + m], 1)] + ([np.stack([p0 + j, p1 + m, p0 + m], 1)] if i > 1 else [])
    return [np.concatenate(v) for v in (V_, N_, U_, W_, F_)]


def abrir_mapa(objetos):
    """Junta as peças e dá a cada recorte do molde um lugar só dele no mapa novo. As UV antigas ficam em `antes`."""
    for o in objetos:
        o.data.uv_layers[0].name = "antes"
        o.data.uv_layers.new(name="novo", do_init=True)
        o.data.uv_layers.active = o.data.uv_layers["novo"]
    o = juntar(objetos, "roupa")
    for x in bpy.context.scene.objects:
        x.select_set(x is o)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=.003, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    return o


def vestir():
    limpar()
    pecas, quem, corte = [], [], []
    for nome in PANOS:
        with bpy.data.libraries.load(f"{CAIMENTO}/{nome}.blend") as (_, para):
            para.objects = [nome]
        o = para.objects[0]
        bpy.context.scene.collection.objects.link(o)
        o.vertex_groups.remove(o.vertex_groups["preso"])
        pecas.append(o)
        # a que parte do jogo pertence cada face: a da face de onde ela nasceu
        bruta = trazer(nome)[0]
        C = np.array([p.center[:] for p in bruta.data.polygons])
        g = Glb(ORIGINAL)
        T, dona = [], []
        for m in g.json["meshes"]:
            n = m["name"].split(".")[0]
            if n.startswith(nome + "__"):
                p = g.parte(n)
                T.append(p["P"][p["F"]].mean(1))
                dona += [n] * len(p["F"])
        arv = BVHTree.FromPolygons(np.concatenate([g.parte(n)["P"][g.parte(n)["F"]].reshape(-1, 3) for n in dict.fromkeys(dona)]).tolist(), np.arange(len(dona) * 3).reshape(-1, 3).tolist())
        perto = [arv.find_nearest(c) for c in C.tolist()]
        log(nome, "faces", len(C), "maior distância à parte do jogo", round(max(p[3] for p in perto) * 1000, 2), "mm")
        quem += np.repeat([dona[p[2]] for p in perto], 4).tolist()
        assert len(o.data.polygons) == len(C) * 4
        corte.append(assentar(o, bruta) if nome == "shirt" else np.zeros(len(o.data.vertices)))
        bpy.data.objects.remove(bruta)
    dono, corte = np.concatenate([np.full(len(o.data.vertices), i) for i, o in enumerate(pecas)]), np.concatenate(corte)
    o = abrir_mapa(pecas)
    me = o.data
    P, N = vetor(me.vertices, "co", 3).astype(float), vetor(me.vertices, "normal", 3).astype(float)
    E = vetor(me.edges, "vertices", 2, np.int32)
    ossos = [g.name for g in o.vertex_groups]
    W = np.zeros((len(P), len(ossos)))
    for v in me.vertices:
        for k in v.groups:
            W[v.index, k.group] = k.weight
    # onde o pano sobe e onde afunda, para o desgaste e a sujeira
    med = vizinhanca(E, len(P), P)
    crista = ((P - med) * N).sum(1) / np.linalg.norm(P[E[:, 0]] - P[E[:, 1]], axis=1).mean()
    crista = vizinhanca(E, len(P), crista[:, None], 2)[:, 0]
    crista /= np.percentile(np.abs(crista), 92)
    g = Glb(ORIGINAL)
    outros = []
    for n in ("body__h0", "body__h32", "boots", "holster__h0"):
        q = g.parte(n)
        m = bpy.data.meshes.new(n)
        m.from_pydata(q["P"].tolist(), [], q["F"].tolist())
        x = bpy.data.objects.new(n, m)
        bpy.context.scene.collection.objects.link(x)
        outros.append(x)
    me.materials.append(bpy.data.materials.new("m"))
    luz = np.clip(oclusao(o, .10, 128, outros), 0, 1)
    # cantos únicos: o mesmo ponto pode ter dois lugares no mapa ou duas partes do jogo
    li = vetor(me.loops, "vertex_index", 1, np.int32)
    novo, antigo = vetor(me.uv_layers["novo"].data, "uv", 2).astype(float), vetor(me.uv_layers["antes"].data, "uv", 2).astype(float)
    novo[:, 1], antigo[:, 1] = 1 - novo[:, 1], 1 - antigo[:, 1]
    quad = np.array([p.vertices[:] for p in me.polygons])
    canto = np.arange(len(li)).reshape(-1, 4)
    assert (li.reshape(-1, 4) == quad).all()
    corta = np.linalg.norm(P[quad[:, 0]] - P[quad[:, 2]], axis=1) <= np.linalg.norm(P[quad[:, 1]] - P[quad[:, 3]], axis=1)
    F = np.where(corta[:, None], canto[:, [0, 1, 2, 0, 2, 3]], canto[:, [1, 2, 3, 1, 3, 0]]).reshape(-1, 3)
    de_quem = np.repeat(np.array(quem), 2)
    os.makedirs(PECAS, exist_ok=True)
    m = Mapa([{"P": P[li], "N": N[li], "UV": novo, "antes": antigo, "luz": luz[li], "crista": crista[li], "corte": corte[li], "calca": dono[li].astype(float), "F": F}], 4096)
    # um canto vazio do mapa para o botão
    vazio = np.ones((m.lado // 32, m.lado // 32), bool)
    vazio[m.onde // m.lado // 32, m.onde % m.lado // 32] = False
    livre = np.argwhere(vazio[:-3, :-3] & np.logical_and.reduce([vazio[a:a - 3 or None, b:b - 3 or None][:vazio.shape[0] - 3, :vazio.shape[1] - 3] for a in range(4) for b in range(4)]))
    canto_livre = (livre[0][::-1] * 32 + 12) / m.lado, 104 / m.lado
    frente = de_quem[np.argmin(np.linalg.norm(P[li[F]].mean(1) - np.array([0, P[(np.abs(P[:, 0]) < .02) & (np.abs(P[:, 2] - 1.32) < .02), 1].min(), 1.32]), axis=1))]
    for n in dict.fromkeys(quem):
        f = F[de_quem == n]
        chave = np.concatenate([li[f.ravel()][:, None], np.round(novo[f.ravel()] * 65536).astype(int)], 1)
        _, primeiro, volta = np.unique(chave, axis=0, return_index=True, return_inverse=True)
        k = f.ravel()[primeiro]
        p = [P[li[k]], N[li[k]], novo[k], W[li[k]], volta.reshape(-1, 3)]
        if n == frente:
            mais = botoes(P[dono == 0], N[dono == 0], W[dono == 0], canto_livre)
            mais[4] = mais[4] + len(k)
            p = [np.concatenate(v) for v in zip(p, mais)]
        np.savez(f"{PECAS}/{n}.npz", P=p[0], N=p[1], UV=p[2], W=p[3], ossos=ossos, F=p[4])
        log(n, len(p[4]), "triângulos", len(p[0]), "vértices", "com os botões" * (n == frente))
    log("mapa", f"{len(m.onde) / m.lado ** 2:.0%} coberto,", round(float(np.median(m.tu[m.tri])) * 1000, 2), "mm por ponto")
    pintar_roupa(m, [round(v * m.lado) for v in (*canto_livre[0], canto_livre[1])])


def pintar_roupa(m, botao):
    P, luz, cr, calca, uv, corte = m.ler("P"), m.ler("luz"), np.clip(m.ler("crista"), -1.5, 1.5), m.ler("calca") > .5, m.ler("antes"), m.ler("corte")
    x, y, z = P.T
    a = ler_imagem(f"{ANTES}/casual_albedo.png")[..., :3]
    L = a @ np.array([.30, .59, .11], np.float32)
    raz = np.clip(L / np.maximum(borrar(L, 9), .012), .55, 1.45)
    det = m.amostrar(raz[..., None], uv)[:, 0]
    asp0 = m.amostrar(ler_imagem(f"{ANTES}/casual_orm.png")[..., 1:2], uv)[:, 0]
    n0 = m.amostrar(ler_imagem(f"{ANTES}/casual_normal.png")[..., :3], uv) * 2 - 1
    n0 = m.trocar_de_mapa(n0 / np.linalg.norm(n0, axis=1, keepdims=True), "antes")
    n0[:, :2] *= np.where(calca, 1.0, .75 + .30 * corte)[:, None]
    # a vista: a beirada solta, a costura do outro lado e os pontos
    d, frente = x - VISTA[0](z), ~calca * suave(-y, .01, .03) * suave(-z, -1.480, -1.465)
    meia = VISTA[1]
    ponto = monte(np.abs(d) - (meia - .0032), .0011) * suave(np.sin(z * 2 * np.pi / .0032), -.5, .3)
    n0 = somar_normais(n0, m.relevo(frente * (suave(d, -meia - .0008, -meia + .0008) * .0011 * suave(-d, -meia - .0010, -meia + .0010) - ponto * .00035), 1.))
    # dobras de brim que a simulação não faz: atrás e dos lados do joelho, empilhadas na bota e abrindo da virilha
    Q = np.stack([x * .42, y * .42, z * 1.25], 1) + fbm(P, 9, 61, 2)[:, None] * np.array([0, 0, .030], np.float32)
    onde = calca * np.clip(monte(z - .50, .085) * (.45 + .55 * suave(y, -.06, .03)) + suave(-z, -.47, -.33) * .9 + monte(z - .86, .07) * monte(np.abs(x) - .06, .07) * suave(-y, -.02, .06) * .8, 0, 1)
    dobra = np.clip(cristas(Q, 27, 63), -.6, 1)
    n0 = somar_normais(n0, m.relevo(dobra * onde * 4.2e-3, 1.))
    luz = np.clip(luz, 0, 1)
    a = np.clip((luz - .08) / .80, 0, 1) * (1 - .25 * onde * np.clip(-dobra, 0, 1))
    sobe, desce = np.clip(cr, 0, 1), np.clip(-cr, 0, 1)
    largo, fino = fbm(P, 11, 3, 3), fbm(P, 85, 7, 3)

    # camisa: algodão cru, encardida nos punhos, na cintura e na gola
    c = np.array([.790, .770, .725], np.float32) * (det ** .75)[:, None] * (1 + .07 * sobe - .13 * desce + .05 * largo + .03 * fino)[:, None]
    braco = suave(np.abs(x) * .80 - z * .60, .80 * .43 - .60 * 1.24, .80 * .57 - .60 * 1.08)
    suja = np.clip(braco * .75 + suave(-z, -1.17, -1.05) * .8 + suave(z, 1.555, 1.60) * .55 + suave(-a, -.45, -.10) * .5, 0, 1) * suave(largo + fino * .5, -.45, .55)
    pinga = suave(celulas(P * np.array([1, 1, .6]), 26, 5)[0], .22, .10) * suave(fbm(P, 9, 15, 2), .05, .30)
    c *= 1 - (suja * .62 + pinga * .22)[:, None] * np.array([.30, .40, .54], np.float32)
    asp = .80 + suja * .06 - sobe * .03 + fino * .03

    # calça: brim quase preto, gasto nas coxas, nos joelhos e nas costuras
    gasto = np.clip(suave(-y, .02, .10) * (monte(z - .86, .13) * .55 + monte(z - .53, .09) * .85) + suave(y, .03, .07) * monte(z - .95, .08) * .5, 0, 1)
    fio = .5 + .5 * np.sin((x * .7 + y * .7 + z) * 2 * np.pi / .0016)
    j = np.array([.040, .043, .053], np.float32) * (det ** 1.15)[:, None] * (1 + .25 * largo + .16 * fino)[:, None]
    claro = np.clip(gasto * (.45 + .55 * sobe) + sobe * .22 + np.clip(det - 1.06, 0, .3) * 1.3, 0, 1) * (.75 + .5 * fio * .5)
    j = j + claro[:, None] * np.array([.066, .070, .083], np.float32) * (1 - .6 * desce)[:, None]
    lama = suave(-z, -.42, -.24) * suave(fbm(P, 30, 21, 3) + .25, 0, .6) * .5
    j = j * (1 - lama[:, None]) + lama[:, None] * np.array([.070, .058, .046], np.float32)
    cinto = suave(z, 1.038, 1.046)
    aspj = np.clip(.80 - claro * .06 + fino * .04 + lama * .10, .5, .95) * (1 - cinto) + cinto * np.clip(asp0 * .62, .35, .6)

    c *= 1 - (frente * (monte(d + meia + .0012, .0016) * .30 + ponto * .16))[:, None]
    c = np.where(calca[:, None], j, c) * (a ** .30)[:, None]
    asp = np.where(calca, aspj, asp)
    cor, nor, orm = m.imagem(np.clip(c, 0, 1)), cor_da_normal(m.imagem(n0)), m.imagem(np.stack([a, np.clip(asp, .2, 1), np.zeros_like(a)], 1))
    # o botão: madrepérola com quatro furos e a linha cruzada
    bx, by, lado = botao
    q = (np.stack(np.meshgrid(np.arange(lado), np.arange(lado)), 2) + .5) / lado * 2 - 1
    r, furos = np.linalg.norm(q, axis=2), np.min([np.hypot(q[..., 0] - fx, q[..., 1] - fy) for fx in (-.19, .19) for fy in (-.19, .19)], 0)
    linha = np.minimum(np.abs(np.abs(q[..., 0]) - .19) / .05, 1) * (np.abs(q[..., 1]) < .19) + (np.abs(q[..., 1]) >= .19)
    brilho = .50 + .10 * np.sin(q[..., 0] * 5 + q[..., 1] * 3) - .16 * suave(r, .80, .98) + .10 * monte(r - .66, .14)
    tom = np.where(furos < .085, .05, brilho * np.where(linha < 1, .80, 1))[..., None] * np.array([1, .97, .90])
    cor[by:by + lado, bx:bx + lado] = tom
    nor[by:by + lado, bx:bx + lado] = np.array([.5, .5, 1])
    orm[by:by + lado, bx:bx + lado] = np.stack([np.where(furos < .11, .35, 1), np.full_like(r, .34), np.zeros_like(r)], 2)
    gravar_imagem(cor, f"{DEPOIS}/casual_albedo.png")
    gravar_imagem(nor, f"{DEPOIS}/casual_normal.png")
    gravar_imagem(metade(orm), f"{DEPOIS}/casual_orm.png")
    log("roupa pintada; camisa", c[~calca].mean(0).round(3), "calça", c[calca].mean(0).round(3))


def botas():
    """As mesmas botas, com couro de verdade: vincos no tornozelo e no peito do pé, raspões no bico, beiradas gastas e barro na sola."""
    g = Glb(ORIGINAL)
    p = g.parte("boots")
    ossos, onde = g.ossos(), None
    del p["J"], p["W"]
    limpar()
    me = bpy.data.meshes.new("botas")
    me.from_pydata(p["P"].tolist(), [], p["F"].tolist())
    me.materials.append(bpy.data.materials.new("m"))
    me.update()
    o = bpy.data.objects.new("botas", me)
    bpy.context.scene.collection.objects.link(o)
    p["luz"] = oclusao(o, .05, 96)
    m = Mapa([p], 4096)
    P, N, luz = m.ler("P"), m.ler("N"), np.clip(m.ler("luz"), 0, 1)
    # um pé só: o outro usa o mesmo mapa
    P = P * np.array([1, 1, 1], np.float32)
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
    a0, n0, r0 = (m.amostrar(ler_imagem(f"{ANTES}/boots_{k}.png")[..., :3]) for k in ("albedo", "normal", "orm"))
    n0 = n0 * 2 - 1
    n0 /= np.linalg.norm(n0, axis=1, keepdims=True)
    metal, pelo = r0[:, 2] > .5, (m.onde // m.lado) < m.lado * .1155
    couro = ~metal & ~pelo
    linha = np.clip(np.linalg.norm(n0[:, :2], axis=1) * 2.2 - .12, 0, 1) * couro
    beira = np.clip(borrar(m.imagem(linha, False)[..., 0], 6).ravel()[m.onde] * 2.4, 0, 1)
    Q = np.stack([x, y, z], 1)
    # o pé aponta para fora: o eixo dele no chão
    bico, calcanhar = Q[np.argmin(y)], Q[np.argmax(y)]
    e = (bico - calcanhar) * np.array([1, 1, 0])
    e /= np.linalg.norm(e)
    t = (Q - calcanhar) @ e / ((bico - calcanhar) @ e)
    cima = np.clip(N[:, 2], 0, 1)
    peito = monte(t - .70, .055) * suave(z, .045, .075) * suave(cima, .15, .55)
    tornozelo = monte(z - .135, .050) * suave(t, .30, .55) + monte(z - .115, .035) * suave(-t, -.22, -.05) * .8
    # vincos: cristas compridas de través no pé, e em volta do tornozelo
    ao_longo = np.stack([Q @ e, Q @ np.array([-e[1], e[0], 0]) * .22, z * .5], 1)
    v1 = np.clip(cristas(ao_longo, 105, 5), 0, 1) ** 4
    v2 = np.clip(cristas(Q * np.array([.28, .28, 1.]) + fbm(Q, 25, 9, 2)[:, None] * .004, 70, 11), 0, 1) ** 4
    h = -(v1 * peito * 1.0e-3 + v2 * np.clip(tornozelo, 0, 1) * 1.3e-3) + fbm(Q, 32, 13, 3) * .55e-3 + fbm(Q, 150, 17, 2) * .07e-3
    h *= couro & (z > .012)
    vinco = np.clip(v1 * peito + v2 * np.clip(tornozelo, 0, 1), 0, 1)
    fino, largo = fbm(Q, 170, 19, 3), fbm(Q, 16, 23, 3)
    # raspões: riscos curtos no bico, no calcanhar e por dentro
    risco = suave(cristas(Q * np.array([.5, .5, 1.6]), 300, 31), .72, .98) * suave(fbm(Q, 38, 33, 2), .05, .40)
    onde = np.clip(suave(t, .80, .97) * suave(-z, -.085, -.03) + suave(-t, -.10, -.02) * suave(-z, -.10, -.03) + .22, 0, 1)
    raspa = np.clip(risco * onde * 1.2 + suave(fino + largo * .4, .28, .62) * onde * .55 + beira * .50, 0, 1) * couro
    a = np.clip((luz - .10) / .80, 0, 1)
    c = np.array([.046, .037, .031], np.float32) * (1 + .22 * largo + .14 * fino)[:, None] * (.75 + .5 * np.clip(r0[:, 1:2] * 1.2, 0, 1))
    c = c * (1 - .45 * vinco[:, None]) + raspa[:, None] * np.array([.105, .076, .055], np.float32)
    barro = np.clip(suave(-z, -.050, -.008) * .95 + suave(-z, -.13, -.03) * suave(fbm(Q, 60, 41, 3), .02, .40) * .75, 0, 1) * suave(fbm(Q, 45, 43, 2) + .45, 0, .55) * ~metal
    c = np.where(couro[:, None], c, a0 * (np.array([1.15, 1.05, .95], np.float32) if pelo.any() else 1)) if True else c
    c = np.where(metal[:, None], np.array([.46, .44, .41], np.float32) * (1 + .12 * largo + .10 * fino)[:, None], c)
    c = c * (1 - barro[:, None]) + barro[:, None] * np.array([.082, .066, .050], np.float32) * (1 + .3 * fino)[:, None]
    asp = np.where(metal, .30 + .12 * np.clip(fino + .3, 0, 1), np.where(pelo, .95, np.clip(.47 + .07 * largo + .05 * fino + raspa * .20 + vinco * .10, .3, .85)))
    asp = asp * (1 - barro) + barro * .88
    n = somar_normais(n0 * np.array([.9, .9, 1.], np.float32), m.relevo(h, 1.))
    gravar_imagem(m.imagem(np.clip(c * (a ** .35)[:, None], 0, 1)), f"{DEPOIS}/boots_albedo.png")
    gravar_imagem(cor_da_normal(m.imagem(n)), f"{DEPOIS}/boots_normal.png")
    gravar_imagem(metade(m.imagem(np.stack([a, asp, metal * (1 - barro)], 1))), f"{DEPOIS}/boots_orm.png")
    log("botas", "cor média do couro", c[couro].mean(0).round(3), "raspão", round(float(raspa[couro].mean()), 2), "barro", round(float(barro.mean()), 2))


if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["simular", "vestir", "botas"]
    if "simular" == a[0]:
        for n in [n for n in a[1:] if n != "vestir"] or PANOS:
            simular(*n.split(":"))
    if "vestir" in a:
        vestir()
    if "botas" in a:
        botas()
