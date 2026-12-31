"""Baixa do Poly Haven (CC0) os modelos e texturas de Dados/acervo.json, conferindo a soma md5 de cada arquivo.

    python -I -X utf8 Scripts/baixar_acervo.py C:/Dev/Acervo/polyhaven

O acervo bruto fica fora do projeto: aqui entram só os arquivos já preparados por Scripts/blender/.
"""
import concurrent.futures as cf
import hashlib
import json
import os
import sys
import urllib.request

LISTA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Dados", "acervo.json")
AGENTE = {"User-Agent": "asset-fetch/1.0"}
MAPAS = {"diff": ("Diffuse", "diff", "col_1", "Color"), "nor": ("nor_gl",), "arm": ("arm",), "disp": ("Displacement",)}


def ler(url, tentativas=4):
    for vez in range(tentativas):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=AGENTE), timeout=120) as resposta:
                return resposta.read()
        except OSError:
            if vez == tentativas - 1:
                raise


def arquivos_do_modelo(nome, resolucao):
    lista = json.loads(ler("https://api.polyhaven.com/files/" + nome))["gltf"]
    resolucao = resolucao if resolucao in lista else sorted(lista)[-1]
    raiz = lista[resolucao]["gltf"]
    yield raiz["url"], f"modelos/{nome}/{nome}.gltf", raiz["md5"], raiz["size"]
    for parte, dados in raiz["include"].items():
        parte = os.path.normpath(parte).replace("\\", "/")
        assert not parte.startswith(("..", "/")), parte
        yield dados["url"], f"modelos/{nome}/{parte}", dados["md5"], dados["size"]


def arquivos_da_textura(nome, resolucao):
    lista = json.loads(ler("https://api.polyhaven.com/files/" + nome))
    for mapa, nomes in MAPAS.items():
        for chave in nomes:
            if resolucao in lista.get(chave, {}):
                formatos = lista[chave][resolucao]
                # a altura em 16 bits vem em png; em jpg ela sai em degraus
                formato = "png" if mapa == "disp" and "png" in formatos else "jpg" if "jpg" in formatos else "png"
                dados = formatos[formato]
                yield dados["url"], f"texturas/{nome}/{nome}_{mapa}.{formato}", dados["md5"], dados["size"]
                break
        else:
            print("  sem mapa", mapa, "em", nome)


def baixar(url, destino, md5, _tamanho):
    if os.path.exists(destino):
        with open(destino, "rb") as arquivo:
            if hashlib.md5(arquivo.read()).hexdigest() == md5:
                return 0
    dados = ler(url)
    if hashlib.md5(dados).hexdigest() != md5:
        raise OSError("a soma não confere: " + url)
    os.makedirs(os.path.dirname(destino), exist_ok=True)
    with open(destino, "wb") as arquivo:
        arquivo.write(dados)
    return len(dados)


def main():
    pasta = sys.argv[1]
    with open(LISTA, encoding="utf-8") as arquivo:
        lista = json.load(arquivo)
    pedidos = [(arquivos_do_modelo, n, r) for r, nomes in lista["modelos"].items() for n in nomes]
    pedidos += [(arquivos_da_textura, n, r) for r, nomes in lista["texturas"].items() for n in nomes]
    with cf.ThreadPoolExecutor(10) as fila:
        tudo = [a for parte in fila.map(lambda p: list(p[0](p[1], p[2])), pedidos) for a in parte]
        print(f"{len(tudo)} arquivos, {sum(a[3] for a in tudo) / 1e9:.2f} GB", flush=True)
        feitos = {fila.submit(baixar, a[0], os.path.join(pasta, a[1]), a[2], a[3]): a for a in tudo}
        falhas, novos = 0, 0
        for tarefa in cf.as_completed(feitos):
            if tarefa.exception():
                falhas += 1
                print("FALHA", feitos[tarefa][0], tarefa.exception())
            else:
                novos += tarefa.result()
    print(f"baixados {novos / 1e9:.2f} GB, {falhas} falhas")
    return 1 if falhas else 0


if __name__ == "__main__":
    sys.exit(main())
