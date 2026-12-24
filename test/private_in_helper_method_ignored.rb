class K
  def a = :a
  def b = :b
  def self.hide(*n) = private(*n)
  hide :a
end
p [(K.new.a rescue $!.class), (K.new.b rescue $!.class)]
