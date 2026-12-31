#pragma once

#include "Components/LightComponent.h"
#include "Components/PrimitiveComponent.h"

/** Canais de luz do jogo: 0 é a praça inteira, 1 a luz que só toca o casario do fundo e 2 as que acompanham os personagens. */
namespace MindLighting
{
	/** Recebe as luzes da praça e as dos personagens. */
	inline void MarkCharacter(UPrimitiveComponent& Part)
	{
		Part.SetLightingChannels(true, false, true);
		// selos e rachaduras são do chão: sem isto, pintariam listras em quem está sobre eles
		Part.SetReceivesDecals(false);
		// o Lumen guarda um retrato da superfície e só o refaz de tempos em tempos: quem surge ou apanha aceso seguiria iluminando o próprio corpo por segundos
		Part.SetAffectDynamicIndirectLighting(false);
	}

	/** Só ilumina personagens. */
	inline void MarkCharacterLight(ULightComponent& Light)
	{
		Light.LightingChannels.bChannel0 = false;
		Light.LightingChannels.bChannel2 = true;
	}
}
