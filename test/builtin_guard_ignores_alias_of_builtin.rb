class Array
  alias_method :old_first, :first
  unless method_defined?(:old_first); def old_first; "fallback"; end; end
end
class Hash
  alias_method :mykeys, :keys
  unless method_defined?(:mykeys); def mykeys; "own"; end; end
end
p [1, 2].old_first
p({a: 1}.mykeys)
