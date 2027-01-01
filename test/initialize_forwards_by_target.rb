# An initialize's `...` into targets that take different arguments: a module's into each class it is mixed into,
# Object's own, and a library's exception.
module Maa
  def initialize(...)
    super(...)
    @m = 1
  end
  attr_reader :m
end
class Eaa < StandardError
  include Maa
end
p Eaa.new.message, Eaa.new("a").message, Eaa.new.m
module Mbb
  def initialize(...)
    super(...)
    @m = 1
  end
  attr_reader :m
end
class Kbb < Array
  include Mbb
end
p Kbb.new(2), Kbb.new, Kbb.new(1, 5), Kbb.new.m
module Mcc
  def initialize(...)
    super(...)
    @m = 1
  end
  attr_reader :m
end
class Pcc
  prepend Mcc
  attr_reader :a
  def initialize(a, b = 2, k: 3) = @a = [a, b, k]
end
p Pcc.new(1).a, Pcc.new(1, 4, k: 5).a, Pcc.new(1).m
module Mdd
  def initialize(...)
    super(...)
    @m = 1
  end
  attr_reader :m
end
class Bdd
  attr_reader :a
  def initialize(a, b = 2, &c) = @a = [a, b, c&.call]
end
class Cdd < Bdd
  include Mdd
end
p Cdd.new(1).a, Cdd.new(1, 4).a, Cdd.new(1) { 7 }.a, Cdd.new(1).m
module Mee
  def initialize(...)
    super(...)
    @m = 1
  end
  attr_reader :m
end
class Oee
  include Mee
end
p Oee.new.m, (Oee.new(1) rescue $!.class)
module Mff
  def initialize(...)
    super(...)
    @m = 1
  end
  attr_reader :m
end
class Off
  include Mff
end
class Eff < StandardError
  include Mff
end
class Pff
  prepend Mff
  attr_reader :a
  def initialize(a, b = 2) = @a = [a, b]
end
p Off.new.m, Eff.new("x").message, Eff.new.message, Pff.new(1).a, Pff.new(1, 3).a
module Mgg
  def initialize(*a, **k, &b)
    super
    @m = 1
  end
  attr_reader :m
end
class Ogg
  include Mgg
end
class Egg < StandardError
  include Mgg
end
class Pgg
  prepend Mgg
  attr_reader :a
  def initialize(a, b = 2) = @a = [a, b]
end
p Ogg.new.m, Egg.new("x").message, Egg.new.message, Pgg.new(1).a, Pgg.new(1, 3).a
Shh = Struct.new(:a, :b)
module Mhh
  def initialize(...)
    super(...)
    @m = 1
  end
  attr_reader :m
end
class Thh < Shh
  include Mhh
end
p Thh.new(1), Thh.new(1, 2), Thh.new.m
class Aii
  attr_reader :v
  def initialize(a, b = 5) = @v = [a, b]
end
class Bii < Aii
  def initialize(...)
    super
    @z = 1
  end
end
class Cii < Bii
  def initialize(...) = super(...)
end
p Cii.new(1).v, Cii.new(1, 2).v, (Cii.new rescue $!.message), Bii.new(3).v
class Kjj
  def initialize(...)
    super
    @a = 1
  end
end
p Kjj.new.class
p((Kjj.new(1) rescue $!.message))
p((Kjj.new(a: 1) rescue $!.message))
class Kkk
  def initialize(...) = super(...)
end
p Kkk.new.class, (Kkk.new(1) rescue $!.class)
require "json"
class Ell < JSON::ParserError
  def initialize(...) = super(...)
end
p Ell.new.message, Ell.new("a").message
