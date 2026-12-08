module AutoHookMod
  def self.included(base)
    $auto_hook_log << base.name
  end

  def greet
    :hi
  end
end
