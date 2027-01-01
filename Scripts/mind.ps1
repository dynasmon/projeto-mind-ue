# Compila, importa os dados, monta a praça, testa, solta os robôs, fotografa, empacota ou abre o Projeto Mind.
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 compilar
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 importar [-Referencia <pasta ProjetoMind-Migracao>]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 montar
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 testar [-Filtro ProjetoMind.Dados]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 equilibrar [-Robo "sword_1m,sword_2m:0,1:2:0.6"]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 acaso [-Robo "7:120"]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 cercar [-Robo "goblin_ladino:0/6"]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 conferir [-Roteiro telas]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 fotografar [-Vista menu]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 empacotar [-Config Shipping]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 abrir
# importar leva os números de Dados\ para os Data Assets e os controles; com -Referencia, traz também texturas, malhas, materiais e animações.
# montar refaz a praça em /Game/Mind/Maps/L_Praca.
# equilibrar põe um robô para lutar as hordas em tempo acelerado e escreve uma linha por partida; -Robo é armas:dificuldades (0 a 3):partidas:reflexo.
# acaso solta um robô que aperta qualquer coisa e confere a cada quadro se o jogo continua são; -Robo é semente:segundos.
# cercar põe o herói parado em cada lugar apertado da praça e cobra que um inimigo o acerte; -Robo é classe:parte/partes, para dividir os lugares.
# conferir joga os roteiros de Dados\ensaios com teclado, controle e mouse de verdade, e cobra o que tem de estar na tela a cada passo.
# fotografar grava em Saved\Fotos a praça vista de cada ponto de Dados\vistas.json.
# empacotar deixa em Builds\<Config>\Windows o jogo pronto, que abre sem o editor. Development aceita as ferramentas de medir; Shipping é a versão final.
param(
	[Parameter(Mandatory)][ValidateSet('compilar', 'importar', 'montar', 'testar', 'equilibrar', 'acaso', 'cercar', 'conferir', 'fotografar', 'empacotar', 'abrir')][string]$Acao,
	[string]$Filtro = 'ProjetoMind',
	[string]$Referencia,
	[string]$Robo,
	[string]$Roteiro,
	[string]$Vista,
	[ValidateSet('Development', 'Shipping')][string]$Config = 'Development'
)
$ErrorActionPreference = 'Stop'
$raiz = Split-Path $PSScriptRoot
$projeto = Join-Path $raiz 'ProjetoMindUE.uproject'

# Onde o Epic Games Launcher instalou a 5.8. A variável UE_5_8 vale mais, se existir.
$motor = $env:UE_5_8
if (-not $motor) {
	$epic = "$env:ProgramData\Epic"
	$lista = "$epic\UnrealEngineLauncher\LauncherInstalled.dat"
	$instalados = @()
	if (Test-Path $lista) { $instalados += (Get-Content -Raw $lista | ConvertFrom-Json).InstallationList }
	# a lista acima só é regravada quando o launcher reinicia; os manifestos valem na hora
	$instalados += Get-ChildItem "$epic\EpicGamesLauncher\Data\Manifests\*.item" -ErrorAction SilentlyContinue | ForEach-Object { Get-Content -Raw $_.FullName | ConvertFrom-Json }
	$motor = $instalados | Where-Object AppName -eq "UE_5.8" | Select-Object -First 1 -ExpandProperty InstallLocation
}
if (-not $motor) { throw 'Unreal 5.8 não encontrada. Instale pelo Epic Games Launcher ou defina a variável UE_5_8 com a pasta dela.' }

function Invoke-Compilacao {
	# UBA é o acelerador de compilação da Epic: sem porta aberta na rede e com cache de 10 GB, no lugar de 40
	& "$motor\Engine\Build\BatchFiles\Build.bat" ProjetoMindUEEditor Win64 Development "-Project=$projeto" -WaitMutex -NoHotReload -UBADisableRemote -UBAStoreCapacityGb=10
}

# Compila antes de usar o editor, para nunca rodar um módulo antigo. Só mostra a compilação se ela falhar.
function Update-Modulo {
	$compilacao = Invoke-Compilacao
	if ($LASTEXITCODE -ne 0) { $compilacao | Out-Host; exit $LASTEXITCODE }
}

# Roda o editor sem janela e mostra o que é nosso e o que deu errado.
function Invoke-Editor([string[]]$Argumentos) {
	$registro = Join-Path $raiz "Saved\Logs\Mind-$Acao.log"
	& "$motor\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $projeto $Argumentos "-log=Mind-$Acao.log" -unattended -nosplash -nosound -nopause | Out-Null
	$codigo = $LASTEXITCODE
	Get-Content -Encoding UTF8 $registro | Where-Object { $_ -match '\[Mind\]|LogMind|: Error:|Fatal error' -and $_ -notmatch 'LogInit: Display: ' } | ForEach-Object { $_ -replace '^(\[[^\]]*\])+', '' }
	if ($codigo -ne 0) { "Falhou (código $codigo). O registro completo está em $registro"; exit $codigo }
}

function Invoke-Python([string]$Script) {
	Invoke-Editor '-run=pythonscript', "-script=$("$PSScriptRoot\$Script".Replace('\', '/'))", '-nullrhi'
}

# Importar e montar regravam arquivos que o editor pode ter abertos, com mudanças ainda não gravadas.
function Assert-EditorFechado {
	$aberto = Get-CimInstance Win32_Process -Filter "Name = 'UnrealEditor.exe'" | Where-Object { $_.CommandLine -like '*ProjetoMindUE.uproject*' }
	if ($aberto) { throw 'O projeto está aberto no editor. Grave o que quiser guardar, feche o editor e rode de novo.' }
}

switch ($Acao) {
	'compilar' {
		Invoke-Compilacao
		exit $LASTEXITCODE
	}
	'importar' {
		if ($Referencia -and -not (Test-Path "$Referencia\malhas_praca")) { throw "Não achei a pasta malhas_praca em '$Referencia'. Passe a pasta ProjetoMind-Migracao." }
		Assert-EditorFechado
		Update-Modulo
		Invoke-Editor '-run=MindImport', '-nullrhi'
		if ($Referencia) {
			foreach ($script in 'importar_arte.py', 'importar_personagens.py', 'importar_efeitos.py', 'importar_sons.py', 'importar_interface.py') { Invoke-Python "$script $((Resolve-Path $Referencia).Path)" }
		}
	}
	'montar' {
		Assert-EditorFechado
		Update-Modulo
		Invoke-Python 'montar_praca.py'
	}
	'testar' {
		Update-Modulo
		$saida = Join-Path $raiz 'Saved\Testes'
		if (Test-Path "$saida\index.json") { Remove-Item "$saida\index.json" }
		& "$motor\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $projeto "-ExecCmds=Automation RunTests $Filtro;Quit" "-ReportExportPath=$saida" -unattended -nullrhi -nosplash -nosound -nopause | Out-Null
		if (-not (Test-Path "$saida\index.json")) { throw "Sem relatório: nenhum teste começa com '$Filtro', ou o editor parou antes do fim. Veja $raiz\Saved\Logs\ProjetoMindUE.log" }
		$r = Get-Content -Raw -Encoding UTF8 "$saida\index.json" | ConvertFrom-Json
		foreach ($t in $r.tests) {
			'{0,-8} {1}' -f $t.state, $t.fullTestPath
			$t.entries | Where-Object { $_.event.type -eq 'Info' -and $_.event.message -match 'valores' } | ForEach-Object { "         $($_.event.message)" }
			$avisos = @($t.entries | Where-Object { $_.event.type -ne 'Info' })
			$avisos | Select-Object -First 5 | ForEach-Object { "         $($_.event.type): $($_.event.message)" }
			if ($avisos.Count -gt 5) { "         ... e mais $($avisos.Count - 5), em Saved\Testes\index.json" }
		}
		# o que o motor acusa antes do primeiro teste não entra no relatório
		$acusados = @(Get-Content -Encoding UTF8 "$raiz\Saved\Logs\ProjetoMindUE.log" | Select-String -Pattern 'Ensure condition failed' -Context 0, 3)
		$acusados | ForEach-Object { "O motor acusou: $(($_.Context.PostContext -replace '^(\[[^\]]*\])+(\w+: Error: ?)?', '').Trim() -join ' ')" }
		$passaram = $r.succeeded + $r.succeededWithWarnings
		"$passaram passaram, $($r.failed) falharam, $($r.notRun) não rodaram"
		# nenhum teste encontrado também é falha: um filtro errado não pode parecer sucesso
		if ($r.failed -gt 0 -or $r.notRun -gt 0 -or $passaram -eq 0 -or $acusados.Count -gt 0) { exit 1 }
	}
	{ $_ -in 'equilibrar', 'acaso', 'cercar' } {
		Update-Modulo
		$jogo = '/Game/Mind/Maps/L_Praca', '-game', '-nullrhi', '-RenderOffscreen', '-DisablePython', '-UseFixedTimeStep', '-FPS=60', '-ExecCmds=t.MaxFPS 0'
		if ($Acao -eq 'equilibrar') {
			Invoke-Editor ($jogo + "-MindEquilibrio=$(if ($Robo) { $Robo } else { 'sword_1m,sword_2m,sword_heavy:1:2:0.6' })")
		} else {
			$opcao, $certo = if ($Acao -eq 'acaso') { "-MindAcaso=$(if ($Robo) { $Robo } else { '1:120' })", 'Acaso: semente .*, 0 falhas' } else { "-MindCerco=$(if ($Robo) { $Robo } else { 'ork_bruto:0/6' })", 'Cerco: .*, 0 a salvo' }
			$linhas = @(Invoke-Editor ($jogo + $opcao))
			$linhas
			if (-not ($linhas -match $certo)) { exit 1 }
		}
	}
	'conferir' {
		$roteiros = @(Get-ChildItem "$raiz\Dados\ensaios\*.json" | Where-Object { -not $Roteiro -or $_.BaseName -eq $Roteiro })
		if (-not $roteiros) { throw "Não há o roteiro '$Roteiro' em Dados\ensaios." }
		Update-Modulo
		$errados = @()
		foreach ($r in $roteiros) {
			# o mouse aponta para o que está desenhado, e a Unreal só ouve um controle por uma janela com tamanho; os outros não precisam da placa de vídeo
			$video = @(if (-not (Select-String -Quiet '"(aponta|mensagem)"' $r.FullName)) { '-nullrhi' })
			$linhas = @(Invoke-Editor (@('/Game/Mind/Maps/L_Praca', '-game', '-DisablePython', '-RenderOffscreen', '-ResX=1280', '-ResY=720', '-UseFixedTimeStep', '-FPS=60', '-ExecCmds=t.MaxFPS 0', "-MindEnsaio=$($r.FullName)") + $video))
			$linhas -match 'Ensaio:' | ForEach-Object { "$($r.BaseName): $($_ -replace '^.*Ensaio: ', '')" }
			if (-not ($linhas -match ' 0 erradas')) { $errados += $r.BaseName }
		}
		if ($errados) { "Falharam: $($errados -join ', ')"; exit 1 }
	}
	'fotografar' {
		$vistas = (Get-Content -Raw -Encoding UTF8 "$raiz\Dados\vistas.json" | ConvertFrom-Json).PSObject.Properties.Name
		if ($Vista -and $Vista -notin $vistas) { throw "Não há a vista '$Vista' em Dados\vistas.json. As que há: $($vistas -join ', ')" }
		Update-Modulo
		$fotos = Join-Path $raiz 'Saved\Fotos'
		# sem Python: os módulos experimentais da Epic só funcionam no editor e, no modo de jogo, enchem o registro de erros
		$argumentos = @('/Game/Mind/Maps/L_Praca', '-game', '-DisablePython', '-RenderOffscreen', '-ResX=1280', '-ResY=720', '-ExecCmds=r.ScreenPercentage 100', "-MindFotos=$fotos")
		if ($Vista) { $argumentos += "-MindVista=$Vista" }
		Invoke-Editor $argumentos
		"As fotos estão em $fotos"
	}
	'empacotar' {
		Assert-EditorFechado
		Update-Modulo
		$destino = Join-Path $raiz "Builds\$Config"
		$registro = Join-Path $raiz "Saved\Logs\Mind-empacotar-$Config.log"
		# os símbolos de depuração (230 MB) só servem para investigar: na versão final ficam em Binaries\Win64, fora do pacote
		$extras = @(if ($Config -eq 'Shipping') { '-nodebuginfo' })
		# os componentes do Visual C++ vão ao lado do jogo, e o instalador deles de reserva: sem isso ele não abre em computador que não os tenha
		$extras += '-prereqs', "-applocaldirectory=$motor\Engine\Binaries\ThirdParty\AppLocalDependencies"
		& "$motor\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$projeto" -noP4 -platform=Win64 "-clientconfig=$Config" -build -skipbuildeditor -cook -stage -pak -package -archive "-archivedirectory=$destino" @extras -unattended -utf8output *> $registro
		$codigo = $LASTEXITCODE
		if ($codigo -ne 0) {
			Get-Content -Encoding Unicode $registro | Select-String -Pattern 'error|ERROR|Error:' | Select-Object -First 20
			"Falhou (código $codigo). O registro completo está em $registro"
			exit $codigo
		}
		# várias licenças do acervo exigem o crédito junto do jogo
		foreach ($texto in 'LICENSE', 'CREDITOS.md') { Copy-Item -LiteralPath (Join-Path $raiz $texto) -Destination "$destino\Windows" -Force }
		Copy-Item -LiteralPath (Join-Path $raiz 'Dados\licencas') -Destination "$destino\Windows" -Recurse -Force
		"O jogo está em $destino\Windows\ProjetoMindUE.exe"
	}
	'abrir' {
		Start-Process "$motor\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$projeto`"", '-ModelContextProtocolStartServer'
	}
}
