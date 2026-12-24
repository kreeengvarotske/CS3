function Get-GameDisplayArguments {
    param([switch] $Windowed)

    if ($Windowed) { return @('-windowed', '-ResX=1280', '-ResY=720') }
    return '-Res=0x0wf'
}

function Get-GameDisplayCommands {
    param([switch] $NoVSync)

    $sync = if ($NoVSync) { 0 } else { 1 }
    return "r.VSync $sync,r.DynamicRes.OperationMode 0,r.ScreenPercentage 100," +
        'r.SecondaryScreenPercentage.GameViewport 100,r.AntiAliasingMethod 1,r.FXAA.Quality 5,r.MotionBlurQuality 0,r.SSR.Quality 0'
}
