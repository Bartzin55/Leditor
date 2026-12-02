"""Native MSI language, install scope and completion dialogs."""
import subprocess

LANGUAGES = {
    "en": ("Install Leditor","Choose who can use Leditor.","Just me","All users (administrator)","Installation complete","Create desktop shortcut","Pin to Start or taskbar…","In Explorer, right-click Leditor and choose the pin option.","Finish"),
    "pt": ("Instalar o Leditor","Escolha quem poderá usar o Leditor.","Somente eu","Todos os usuários (administrador)","Instalação concluída","Criar atalho na área de trabalho","Fixar no Iniciar ou na barra de tarefas…","No Explorer, clique com o botão direito no Leditor e escolha onde fixar.","Concluir"),
    "es": ("Instalar Leditor","Elige quién podrá usar Leditor.","Solo yo","Todos los usuarios (administrador)","Instalación completada","Crear acceso directo en el escritorio","Anclar a Inicio o a la barra de tareas…","En el Explorador, haz clic derecho en Leditor y elige dónde anclarlo.","Finalizar"),
}

def add_wizard(tmp,msi):
    dialogs,controls,events=[],[],[]
    def dialog(name,title,first,default,cancel):
        dialogs.append((name,50,50,330,165,3,title,first,default,cancel))
    def control(d,id,kind,x,y,w,h,text,next=None):
        controls.append((d,id,kind,x,y,w,h,3,None,text,next,None))
    def event(d,button,name,arg,order=1):
        events.append((d,button,name,arg,"1",order))
    dialog("Language","Leditor","en","en","Cancel")
    control("Language","Title","Text",15,12,295,22,"Choose your language / Idioma")
    for i,(code,label) in enumerate([("en","English"),("pt","Português"),("es","Español")]):
        control("Language",code,"PushButton",65,42+i*26,200,21,label,["pt","es","Cancel"][i])
        event("Language",code,"[UILANG]",code)
        event("Language",code,"NewDialog","Scope"+code,2)
    control("Language","Cancel","PushButton",240,135,75,18,"Cancel","en")
    event("Language","Cancel","EndDialog","Exit")
    for code,(title,prompt,user,system,done,desk,pin,hint,finish) in LANGUAGES.items():
        d="Scope"+code
        dialog(d,title,"User","User","Back")
        control(d,"Prompt","Text",15,12,295,20,prompt)
        for i,(id,label,scope) in enumerate([("User",user,"1"),("Machine",system,"{}")]):
            control(d,id,"PushButton",45,45+i*32,240,24,label,"Machine" if i==0 else "Back")
            event(d,id,"[MSIINSTALLPERUSER]",scope)
            event(d,id,"EndDialog","Return",2)
        control(d,"Back","PushButton",16,135,65,18,"<","User")
        event(d,"Back","NewDialog","Language")
        d="Done"+code
        dialog(d,done,"Desktop","Finish","Finish")
        control(d,"Desktop","PushButton",20,25,285,23,desk,"Pin")
        control(d,"Pin","PushButton",20,55,285,23,pin,"Finish")
        control(d,"Hint","Text",20,84,285,34,hint)
        control(d,"Finish","PushButton",225,135,80,20,finish,"Desktop")
        event(d,"Desktop","DoAction","MakeDesktop")
        event(d,"Pin","DoAction","ShowPin")
        event(d,"Finish","EndDialog","Return")
    shortcut = r'''[SystemFolder]WindowsPowerShell\v1.0\powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -Command "$w=New-Object -ComObject WScript.Shell; $p=Join-Path ($w.SpecialFolders.Item('Desktop')) 'Leditor.lnk'; if (!(Test-Path -LiteralPath $p)) { $s=$w.CreateShortcut($p); $s.TargetPath=(Get-Item -LiteralPath 'bin\leditor.exe').FullName; $s.Save() }"'''
    actions=[("MakeDesktop",34,"INSTALLDIR",shortcut,None),("ShowPin",226,"WindowsFolder",r'explorer.exe /select,"[INSTALLDIR]bin\leditor.exe"',None)]
    def table(name,columns,types,keys,rows):
        path=tmp/(name+".idt")
        lines=[columns.split(),types.split(),[name,*keys.split()],*rows]
        path.write_bytes(('\r\n'.join('\t'.join('' if v is None else str(v) for v in row) for row in lines)+'\r\n').encode('utf-8'))
        subprocess.run(["msibuild",msi,"-i",path],check=True)
    table("Dialog","Dialog HCentering VCentering Width Height Attributes Title Control_First Control_Default Control_Cancel","s72 i2 i2 i2 i2 I4 L128 s50 S50 S50","Dialog",dialogs)
    table("Control","Dialog_ Control Type X Y Width Height Attributes Property Text Control_Next Help","s72 s50 s20 i2 i2 i2 i2 I4 S50 L0 S50 L50","Dialog_ Control",controls)
    table("ControlEvent","Dialog_ Control_ Event Argument Condition Ordering","s72 s50 s50 l255 S255 I2","Dialog_ Control_ Event Argument Condition",events)
    table("CustomAction","Action Type Source Target ExtendedType","s72 i2 S72 S0 I4","Action",actions)
    def schedule(action,condition,seq):
        query=f"INSERT INTO InstallUISequence (Action, Condition, Sequence) VALUES ('{action}', '{condition}', {seq})"
        subprocess.run(["msibuild",msi,"-q",query],check=True)
    schedule("Language","NOT Installed AND NOT REMOVE",10)
    for index,code in enumerate(LANGUAGES):
        schedule("Done"+code,'NOT Installed AND NOT REMOVE AND UILANG="'+code+'"',6800+index)
