# Compila, testa ou abre o Projeto Mind.
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 compilar
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 testar [-Filtro ProjetoMind.Dados]
#   powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 abrir
param(
	[Parameter(Mandatory)][ValidateSet('compilar', 'testar', 'abrir')][string]$Acao,
	[string]$Filtro = 'ProjetoMind'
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

switch ($Acao) {
	'compilar' {
		Invoke-Compilacao
		exit $LASTEXITCODE
	}
	'testar' {
		# compila antes, para nunca testar um módulo antigo
		$compilacao = Invoke-Compilacao
		if ($LASTEXITCODE -ne 0) { $compilacao; exit $LASTEXITCODE }
		$saida = Join-Path $raiz 'Saved\Testes'
		if (Test-Path "$saida\index.json") { Remove-Item "$saida\index.json" }
		& "$motor\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $projeto "-ExecCmds=Automation RunTests $Filtro;Quit" "-ReportExportPath=$saida" -unattended -nullrhi -nosplash -nosound -nopause | Out-Null
		if (-not (Test-Path "$saida\index.json")) { throw "Sem relatório: nenhum teste começa com '$Filtro', ou o editor parou antes do fim. Veja $raiz\Saved\Logs\ProjetoMindUE.log" }
		$r = Get-Content -Raw -Encoding UTF8 "$saida\index.json" | ConvertFrom-Json
		foreach ($t in $r.tests) {
			'{0,-8} {1}' -f $t.state, $t.fullTestPath
			$avisos = @($t.entries | Where-Object { $_.event.type -ne 'Info' })
			$avisos | Select-Object -First 5 | ForEach-Object { "         $($_.event.type): $($_.event.message)" }
			if ($avisos.Count -gt 5) { "         ... e mais $($avisos.Count - 5), em Saved\Testes\index.json" }
		}
		$passaram = $r.succeeded + $r.succeededWithWarnings
		"$passaram passaram, $($r.failed) falharam, $($r.notRun) não rodaram"
		# nenhum teste encontrado também é falha: um filtro errado não pode parecer sucesso
		if ($r.failed -gt 0 -or $r.notRun -gt 0 -or $passaram -eq 0) { exit 1 }
	}
	'abrir' {
		Start-Process "$motor\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$projeto`"", '-ModelContextProtocolStartServer'
	}
}
