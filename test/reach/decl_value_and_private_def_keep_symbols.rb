# Value-position visibility / attr declarations, symbols inside a `private def`
# body, and a custom class method named `attr_reader` must keep the symbol
# runtime and evaluate as in CRuby.
# present: sp_sym_intern
class DeclValues
  def foo
    1
  end

  VIS_RET = private(:foo)
  ATTR_RET = attr_reader(:a)

  private def secret
    :hidden
  end

  def reveal
    secret
  end
end

class CustomAttr
  def self.attr_reader(sym)
    puts "custom:#{sym}"
  end
end

p DeclValues::VIS_RET
p DeclValues::ATTR_RET
p DeclValues.new.reveal
CustomAttr.attr_reader(:hello)
