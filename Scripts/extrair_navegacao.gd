extends SceneTree
## Tira a malha de navegação do jogo original e grava em Dados/navegacao.json, para o teste ProjetoMind.Praca.Navegacao.
## Rode numa cópia do projeto da Godot: só de abrir, ela cria arquivos na pasta.
##   godot --headless --path <cópia de godot/> -s <este arquivo> -- <pasta Dados>

func _initialize() -> void:
	var malha: NavigationMesh = load("res://scenes/nav_plaza.res")
	var pontos := malha.get_vertices()
	var poligonos := []
	for i in malha.get_polygon_count():
		var cantos := []
		for k in malha.get_polygon(i):
			cantos.append([snappedf(pontos[k].x, 0.001), snappedf(pontos[k].y, 0.001), snappedf(pontos[k].z, 0.001)])
		poligonos.append(cantos)
	var limites := malha.filter_baking_aabb
	var dados := {
		"agente": {
			"altura_m": snappedf(malha.agent_height, 0.0001), "degrau_m": snappedf(malha.agent_max_climb, 0.0001),
			"raio_m": snappedf(malha.agent_radius, 0.0001), "rampa_graus": snappedf(malha.agent_max_slope, 0.0001)},
		"celula_m": snappedf(malha.cell_size, 0.0001),
		"limites_m": {
			"menor": [snappedf(limites.position.x, 0.0001), snappedf(limites.position.y, 0.0001), snappedf(limites.position.z, 0.0001)],
			"maior": [snappedf(limites.end.x, 0.0001), snappedf(limites.end.y, 0.0001), snappedf(limites.end.z, 0.0001)]},
		"poligonos": poligonos,
	}
	var arquivo := FileAccess.open(OS.get_cmdline_user_args()[0].path_join("navegacao.json"), FileAccess.WRITE)
	arquivo.store_string(JSON.stringify(dados) + "\n")
	print("navegacao.json: ", poligonos.size(), " polígonos")
	quit()
