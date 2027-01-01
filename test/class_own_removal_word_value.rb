# What a super into Module's remove_method and undef_method answers, the class, held by a local.
class K
  def a = 1
  def b = 2
  def c = 3

  def self.remove_method(n)
    puts "remove #{n}"
    x = super
    p x
    x
  end

  def self.undef_method(n)
    x = super
    puts "undef #{n} of #{x}"
    x
  end

  remove_method :a
  undef_method :b
end
p((K.new.a rescue $!.class), (K.new.b rescue $!.class), K.new.c)
