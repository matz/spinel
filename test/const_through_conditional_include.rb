# A constant read after `include M if flag`: the module's constant where the
# include ran, CRuby's NameError where it did not, a module nested in another
# module that has a constant of the name too; read in the body and in a
# method of the class.
module U
  Scale = 10
  module M
    Scale = 1000
  end
end

class K
  include U::M if ARGV.empty?
  p Scale
  def scale = Scale
end
p K.new.scale

module Plain
  Size = 7
end
class L
  include Plain if ARGV.size == 1
  begin
    p Size
  rescue NameError => e
    p e.message
  end
end
