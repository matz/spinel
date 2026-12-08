# Explicit-receiver include of an autoloaded module fires both the autoloaded
# module's hook and sibling known modules' hooks with the explicit receiver
# (including inside another class body and across multiple statements).
$auto_hook_log = []
module AutoHookApi
  def api_tag
    :api
  end
end
module AutoHookKnown
  def self.included(base)
    $auto_hook_log << [:known, base.name]
  end

  def from_known
    :known
  end
end
module AutoHookKnownSplice
  def self.included(base)
    base.extend(AutoHookApi)
  end
end
autoload :AutoHookMod, File.expand_path("autoload_mixin_hook_lib", __dir__)
class AutoHookTarget; end
class AutoHookSpliceTarget; end
class AutoHookTopTarget; end
class AutoHookHost
  AutoHookTarget.include(AutoHookKnown, AutoHookMod)
  AutoHookSpliceTarget.include(AutoHookKnownSplice, AutoHookMod)
end
AutoHookTopTarget.include(AutoHookKnown, AutoHookMod)
p $auto_hook_log
p [AutoHookTarget.new.from_known, AutoHookTarget.new.greet, AutoHookTopTarget.new.from_known, AutoHookTopTarget.new.greet]
p [AutoHookSpliceTarget.api_tag, AutoHookHost.respond_to?(:api_tag)]
