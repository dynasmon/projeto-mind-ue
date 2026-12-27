"""Tira de uma fonte variável (.ttf com eixo de peso) uma fonte comum, no peso pedido.

O motor ignora o eixo e mostraria tudo no peso padrão. As duas fontes que passam por aqui são livres (OFL) e sem nome reservado.
De quebra, os algarismos passam a ser os da altura das maiúsculas (`lnum`), como o original pede à fonte.

    dados = fixar(open("GrenzeGotisch.ttf", "rb").read(), 650)
"""
import struct

# tabelas do eixo, que perdem o sentido, e a assinatura, que deixaria de valer
SOBRAM = ("fvar", "gvar", "avar", "cvar", "HVAR", "VVAR", "MVAR", "STAT", "DSIG", "gasp", "prep")


def _u16(d, p):
    return struct.unpack_from(">H", d, p)[0]


def _u32(d, p):
    return struct.unpack_from(">I", d, p)[0]


def tabelas(d):
    return {d[12 + 16 * i:16 + 16 * i].decode("latin-1"): d[_u32(d, 20 + 16 * i):_u32(d, 20 + 16 * i) + _u32(d, 24 + 16 * i)] for i in range(_u16(d, 4))}


def _montar(t):
    quantas = len(t)
    maior = 2 ** (quantas.bit_length() - 1)
    cabeca = struct.pack(">IHHHH", 0x00010000, quantas, maior * 16, quantas.bit_length() - 1, (quantas - maior) * 16)
    soma = lambda b: sum(struct.unpack(f">{(len(b) + 3) // 4}I", b + b"\0" * (-len(b) % 4))) & 0xFFFFFFFF
    t = dict(t, head=t["head"][:8] + b"\0\0\0\0" + t["head"][12:])
    lugar, indice, corpo = 12 + 16 * quantas, b"", b""
    for nome in sorted(t):
        indice += struct.pack(">4sIII", nome.encode("latin-1"), soma(t[nome]), lugar + len(corpo), len(t[nome]))
        corpo += t[nome] + b"\0" * (-len(t[nome]) % 4)
    tudo = bytearray(cabeca + indice + corpo)
    onde = _u32(tudo, 20 + 16 * sorted(t).index("head"))
    struct.pack_into(">I", tudo, onde + 8, (0xB1B0AFBA - soma(bytes(tudo))) & 0xFFFFFFFF)
    return bytes(tudo)


# --- contornos ---
class Letra:
    """Um glifo. Simples: `pontos` [x, y, na_curva] e `fins` de cada contorno. Composto: `partes` com o resto do registro de cada uma."""

    def __init__(self, d):
        self.fins, self.pontos, self.partes, self.sobreposta = [], [], [], False
        if not d:
            return
        contornos, p = struct.unpack_from(">h", d)[0], 10
        if contornos < 0:
            self._compor(d, p)
            return
        self.fins = list(struct.unpack_from(f">{contornos}H", d, p))
        p += 2 * contornos
        p += 2 + _u16(d, p)
        total, sinais = self.fins[-1] + 1 if self.fins else 0, []
        while len(sinais) < total:
            s = d[p]
            p += 1
            vezes = 1
            if s & 8:
                vezes += d[p]
                p += 1
            sinais += [s] * vezes
        eixos = []
        for curto, igual in ((2, 16), (4, 32)):
            v, lista = 0, []
            for s in sinais:
                if s & curto:
                    v += d[p] if s & igual else -d[p]
                    p += 1
                elif not s & igual:
                    v += struct.unpack_from(">h", d, p)[0]
                    p += 2
                lista.append(v)
            eixos.append(lista)
        self.sobreposta = bool(sinais and sinais[0] & 0x40)
        self.pontos = [[x, y, s & 1] for x, y, s in zip(*eixos, sinais)]

    def _compor(self, d, p):
        while True:
            sinais, qual = struct.unpack_from(">HH", d, p)
            p += 4
            x, y = struct.unpack_from(">hh" if sinais & 1 else ">bb", d, p)
            p += 4 if sinais & 1 else 2
            escala = 2 if sinais & 8 else 4 if sinais & 0x40 else 8 if sinais & 0x80 else 0
            if not sinais & 2:
                raise ValueError("componente preso por pontos: não previsto")
            self.partes.append([sinais, qual, x, y, d[p:p + escala]])
            p += escala
            if not sinais & 0x20:
                return

    def gravar(self, caixa):
        if self.partes:
            saida = struct.pack(">hhhhh", -1, *caixa)
            for i, (sinais, qual, x, y, escala) in enumerate(self.partes):
                sinais = (sinais | 1) & ~(0x20 | 0x100) | (0x20 if i + 1 < len(self.partes) else 0)
                saida += struct.pack(">HHhh", sinais, qual, x, y) + escala
            return saida
        if not self.pontos:
            return b""
        saida = struct.pack(f">hhhhh{len(self.fins)}HH", len(self.fins), *caixa, *self.fins, 0)
        sinais, xs, ys, antes = b"", b"", b"", (0, 0)
        for i, (x, y, curva) in enumerate(self.pontos):
            s = curva | (0x40 if self.sobreposta and i == 0 else 0)
            for passo, curto, igual, eixo in ((x - antes[0], 2, 16, 0), (y - antes[1], 4, 32, 1)):
                if passo == 0:
                    s, b = s | igual, b""
                elif abs(passo) < 256:
                    s, b = s | curto | (igual if passo > 0 else 0), bytes([abs(passo)])
                else:
                    b = struct.pack(">h", passo)
                xs, ys = (xs + b, ys) if eixo == 0 else (xs, ys + b)
            sinais += bytes([s])
            antes = (x, y)
        return saida + sinais + xs + ys


# --- variação ---
def _numeros(d, p):
    """Pontos citados por uma variação; None quando são todos."""
    quantos = d[p]
    p += 1
    if quantos == 0:
        return None, p
    if quantos & 0x80:
        quantos = (quantos & 0x7F) << 8 | d[p]
        p += 1
    lista, ultimo = [], 0
    while len(lista) < quantos:
        controle = d[p]
        p += 1
        for _ in range((controle & 0x7F) + 1):
            if controle & 0x80:
                ultimo += _u16(d, p)
                p += 2
            else:
                ultimo += d[p]
                p += 1
            lista.append(ultimo)
    return lista, p


def _passos(d, p, quantos):
    lista = []
    while len(lista) < quantos:
        controle = d[p]
        p += 1
        vezes = (controle & 0x3F) + 1
        if controle & 0x80:
            lista += [0] * vezes
        elif controle & 0x40:
            lista += struct.unpack_from(f">{vezes}h", d, p)
            p += 2 * vezes
        else:
            lista += struct.unpack_from(f">{vezes}b", d, p)
            p += vezes
    return lista, p


def _preencher(origem, citados, fins):
    """Os pontos que a variação não cita acompanham os vizinhos citados do mesmo contorno."""
    passos, comeco = [0.0] * len(origem), 0
    for fim in fins:
        donos = [i for i in range(comeco, fim + 1) if i in citados]
        for a, b in zip(donos, donos[1:] + donos[:1]):
            passos[a] = citados[a]
            i = a + 1 if a < fim else comeco
            while i != b and donos:
                (menor, da), (maior, db) = sorted(((origem[a], citados[a]), (origem[b], citados[b])), key=lambda par: par[0])
                v = origem[i]
                if menor == maior:
                    passos[i] = da if da == db else 0.0
                else:
                    passos[i] = da if v <= menor else db if v >= maior else da + (db - da) * (v - menor) / (maior - menor)
                i = i + 1 if i < fim else comeco
        comeco = fim + 1
    return passos


def _variar(d, letra, origem, comuns, peso):
    """Soma as variações do glifo no peso pedido. `origem`: pontos, ou o lugar de cada parte, e mais os quatro fantasmas."""
    soma = [[0.0, 0.0] for _ in origem]
    quantas, p, dados = _u16(d, 0), 4, _u16(d, 2)
    todos = None
    if quantas & 0x8000:
        todos, dados = _numeros(d, dados)
    for _ in range(quantas & 0x0FFF):
        tamanho, indice = struct.unpack_from(">HH", d, p)
        p += 4
        if indice & 0x8000:
            pico = struct.unpack_from(">h", d, p)[0] / 16384
            p += 2
        else:
            pico = comuns[indice & 0x0FFF]
        inicio, fim = min(0.0, pico), max(0.0, pico)
        if indice & 0x4000:
            inicio, fim = (v / 16384 for v in struct.unpack_from(">hh", d, p))
            p += 4
        if pico == 0.0 or peso == pico:
            forca = 1.0
        elif peso <= inicio or peso >= fim:
            forca = 0.0
        else:
            forca = (peso - inicio) / (pico - inicio) if peso < pico else (fim - peso) / (fim - pico)
        q, seguinte = dados, dados + tamanho
        citados = todos
        if indice & 0x2000:
            citados, q = _numeros(d, q)
        if citados is None:
            citados = range(len(origem))
        xs, q = _passos(d, q, len(citados))
        ys, q = _passos(d, q, len(citados))
        dados = seguinte
        if forca == 0.0:
            continue
        for eixo, valores in enumerate((xs, ys)):
            por_ponto = {i: v for i, v in zip(citados, valores) if i < len(origem)}
            if letra.pontos and len(por_ponto) < len(origem):
                n = len(letra.pontos)
                cheio = _preencher([o[eixo] for o in origem[:n]], {i: v for i, v in por_ponto.items() if i < n}, letra.fins)
                por_ponto = {**dict(enumerate(cheio)), **{i: v for i, v in por_ponto.items() if i >= n}}
            for i, v in por_ponto.items():
                soma[i][eixo] += v * forca
    return soma


def _caixa(letras, i, guardadas):
    """Limites do contorno, seguindo as partes de um composto."""
    if i in guardadas:
        return guardadas[i]
    letra, cantos = letras[i], []
    for sinais, qual, x, y, escala in letra.partes:
        a, b, c, e = 1.0, 0.0, 0.0, 1.0
        if len(escala) == 2:
            a = e = struct.unpack(">h", escala)[0] / 16384
        elif len(escala) == 4:
            a, e = (v / 16384 for v in struct.unpack(">hh", escala))
        elif len(escala) == 8:
            a, b, c, e = (v / 16384 for v in struct.unpack(">hhhh", escala))
        dela = _caixa(letras, qual, guardadas)
        if dela:
            cantos += [(a * px + c * py + x, b * px + e * py + y) for px in dela[::2] for py in dela[1::2]]
    cantos += [(x, y) for x, y, _ in letra.pontos]
    guardadas[i] = tuple(round(f(c[eixo] for c in cantos)) for f in (min, max) for eixo in (0, 1)) if cantos else None
    return guardadas[i]


# --- algarismos ---
def _algarismos(gsub):
    """Trocas de um glifo por outro pedidas pelo recurso `lnum`."""
    recursos, consultas, trocas = _u16(gsub, 6), _u16(gsub, 8), {}
    quais = set()
    for i in range(_u16(gsub, recursos)):
        nome, onde = struct.unpack_from(">4sH", gsub, recursos + 2 + 6 * i)
        if nome == b"lnum":
            quais.update(struct.unpack_from(f">{_u16(gsub, recursos + onde + 2)}H", gsub, recursos + onde + 4))
    for c in quais:
        base = consultas + _u16(gsub, consultas + 2 + 2 * c)
        for s in range(_u16(gsub, base + 4)):
            tipo, sub = _u16(gsub, base), base + _u16(gsub, base + 6 + 2 * s)
            if tipo == 7:
                tipo, sub = _u16(gsub, sub + 2), sub + _u32(gsub, sub + 4)
            if tipo != 1:
                continue
            cobre, glifos = sub + _u16(gsub, sub + 2), []
            if _u16(gsub, cobre) == 1:
                glifos = list(struct.unpack_from(f">{_u16(gsub, cobre + 2)}H", gsub, cobre + 4))
            else:
                for r in range(_u16(gsub, cobre + 2)):
                    a, b, _ = struct.unpack_from(">HHH", gsub, cobre + 4 + 6 * r)
                    glifos += range(a, b + 1)
            if _u16(gsub, sub) == 1:
                passo = struct.unpack_from(">h", gsub, sub + 4)[0]
                trocas |= {g: (g + passo) & 0xFFFF for g in glifos}
            else:
                trocas |= dict(zip(glifos, struct.unpack_from(f">{_u16(gsub, sub + 4)}H", gsub, sub + 6)))
    return trocas


def _caracteres(cmap):
    """Caractere para glifo, das tabelas Unicode de formato 4 e 12."""
    mapa = {}
    for i in range(_u16(cmap, 2)):
        plataforma, _, onde = struct.unpack_from(">HHI", cmap, 4 + 8 * i)
        if plataforma not in (0, 3):
            continue
        if _u16(cmap, onde) == 12:
            for g in range(_u32(cmap, onde + 12)):
                a, b, glifo = struct.unpack_from(">III", cmap, onde + 16 + 12 * g)
                mapa |= {c: glifo + c - a for c in range(a, b + 1)}
        elif _u16(cmap, onde) == 4:
            n = _u16(cmap, onde + 6) // 2
            fins, inicios, passos, saltos = (onde + 14, onde + 16 + 2 * n, onde + 16 + 4 * n, onde + 16 + 6 * n)
            for s in range(n):
                a, b = _u16(cmap, inicios + 2 * s), _u16(cmap, fins + 2 * s)
                passo, salto = _u16(cmap, passos + 2 * s), _u16(cmap, saltos + 2 * s)
                for c in range(a, min(b, 0xFFFE) + 1):
                    glifo = c if salto == 0 else _u16(cmap, saltos + 2 * s + salto + 2 * (c - a))
                    if salto == 0 or glifo:
                        mapa[c] = (glifo + passo) & 0xFFFF
    return {c: g for c, g in mapa.items() if g}


def _gravar_caracteres(mapa):
    grupos = []
    for c in sorted(mapa):
        if grupos and c == grupos[-1][1] + 1 and mapa[c] == grupos[-1][2] + c - grupos[-1][0]:
            grupos[-1][1] = c
        else:
            grupos.append([c, c, mapa[c]])
    corpo = struct.pack(">HHIII", 12, 0, 16 + 12 * len(grupos), 0, len(grupos)) + b"".join(struct.pack(">III", *g) for g in grupos)
    return struct.pack(">HHHHIHHI", 0, 2, 0, 4, 20, 3, 10, 20) + corpo


def fixar(dados, peso):
    """A fonte comum neste peso, de 100 a 900."""
    t = tabelas(dados)
    fvar, gvar, head = t["fvar"], t["gvar"], bytearray(t["head"])
    if _u16(fvar, 8) != 1 or fvar[_u16(fvar, 4):_u16(fvar, 4) + 4] != b"wght":
        raise ValueError("só fontes com o eixo de peso, e só ele")
    menor, padrao, maior = (v / 65536 for v in struct.unpack_from(">iii", fvar, _u16(fvar, 4) + 4))
    lugar = (peso - padrao) / ((maior - padrao) if peso > padrao else (padrao - menor))

    total = _u16(t["maxp"], 4)
    longo = _u16(head, 50)
    lugares = struct.unpack_from(f">{total + 1}I", t["loca"]) if longo else [2 * v for v in struct.unpack_from(f">{total + 1}H", t["loca"])]
    larguras_ditas = _u16(t["hhea"], 34)
    largas = [struct.unpack_from(">Hh", t["hmtx"], 4 * i) if i < larguras_ditas else (_u16(t["hmtx"], 4 * larguras_ditas - 4), struct.unpack_from(">h", t["hmtx"], 4 * larguras_ditas + 2 * (i - larguras_ditas))[0]) for i in range(total)]
    comuns = [v / 16384 for v in struct.unpack_from(f">{_u16(gvar, 6)}h", gvar, _u32(gvar, 8))]
    if _u16(gvar, 14) & 1:
        variacoes = struct.unpack_from(f">{total + 1}I", gvar, 20)
    else:
        variacoes = [2 * v for v in struct.unpack_from(f">{total + 1}H", gvar, 20)]
    base = _u32(gvar, 16)

    letras, novas_largas = [], []
    for i in range(total):
        d = t["glyf"][lugares[i]:lugares[i + 1]]
        letra = Letra(d)
        largura, folga = largas[i]
        esquerda = struct.unpack_from(">h", d, 2)[0] - folga if d else 0
        origem = [(x, y) for x, y, _ in letra.pontos] or [(parte[2], parte[3]) for parte in letra.partes]
        origem += [(esquerda, 0), (esquerda + largura, 0), (0, 0), (0, 0)]
        trecho = gvar[base + variacoes[i]:base + variacoes[i + 1]]
        soma = _variar(trecho, letra, origem, comuns, lugar) if trecho else [[0.0, 0.0]] * len(origem)
        recuo = esquerda + soma[-4][0]
        for ponto, (x, y) in zip(letra.pontos, soma):
            ponto[0], ponto[1] = round(ponto[0] + x - recuo), round(ponto[1] + y)
        for parte, (x, y) in zip(letra.partes, soma):
            parte[2], parte[3] = round(parte[2] + x), round(parte[3] + y)
        letras.append(letra)
        novas_largas.append(max(0, round(largura + soma[-3][0] - soma[-4][0])))

    guardadas, glyf, loca, hmtx = {}, b"", [0], b""
    for i, letra in enumerate(letras):
        caixa = _caixa(letras, i, guardadas) or (0, 0, 0, 0)
        glyf += letra.gravar(caixa)
        glyf += b"\0" * (-len(glyf) % 4)
        loca.append(len(glyf))
        hmtx += struct.pack(">Hh", novas_largas[i], caixa[0])
    caixas = [c for c in guardadas.values() if c]
    struct.pack_into(">hhhh", head, 36, *(min(c[0] for c in caixas), min(c[1] for c in caixas), max(c[2] for c in caixas), max(c[3] for c in caixas)))
    struct.pack_into(">H", head, 50, 1)
    hhea, os2 = bytearray(t["hhea"]), bytearray(t["OS/2"])
    struct.pack_into(">H", hhea, 10, max(novas_largas))
    struct.pack_into(">H", hhea, 34, total)
    struct.pack_into(">H", os2, 4, round(peso))
    mapa, trocas = _caracteres(t["cmap"]), _algarismos(t["GSUB"])
    mapa |= {c: trocas[mapa[c]] for c in range(ord("0"), ord("9") + 1) if mapa.get(c) in trocas}
    t = {nome: v for nome, v in t.items() if nome not in SOBRAM}
    t |= {"glyf": glyf, "loca": struct.pack(f">{total + 1}I", *loca), "hmtx": hmtx, "head": bytes(head), "hhea": bytes(hhea), "OS/2": bytes(os2), "cmap": _gravar_caracteres(mapa)}
    return _montar(t)
