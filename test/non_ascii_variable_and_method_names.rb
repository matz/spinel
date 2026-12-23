# A global variable, an instance and a class variable, a method and a
# keyword argument with a name outside ASCII are each a slot of their own,
# named in UTF-8 as locals and constants are.
$gü = 1
$gü += 2
p $gü
p defined?($gü)
class Kö
  @@zä = 5
  def initialize; @ü = 3; end
  def grüß(wört: 4) = [@ü, @@zä, wört]
  def self.zä = @@zä
  attr_reader :ü
  define_method(:äh) { |ö = 1| ö + @ü }
end
k = Kö.new
p k.grüß
p k.grüß(wört: 9)
p k.ü
p Kö.zä
p k.instance_variables
p k.instance_variable_get(:@ü)
p Kö.class_variables
p k.respond_to?(:grüß)
p k.send(:grüß, wört: 1)
alias $hä $gü
p $hä
$hä = 7
p $gü
$ö ||= 8
p $ö
p [k.method(:grüß).call(wört: 2), k.public_send(:grüß)]
p k.äh, k.äh(2)
p Kö.instance_methods(false).sort
h = { "ü": 1, ü2: 2 }
p h
p(->(ä:, **rest) { [ä, rest] }.call(ä: 1, ö: 2))
