# A gem with two limits of `xpin compile --select` for an autoload of a
# path of the run. The first is a constant whose value comes from a
# constant of the autoload: spinel does not know the type of that value,
# and it does not keep GREETING. The second is the class Base of an
# autoload, for a class of a program that has it as its superclass.
module Chaingem
  dir = File.expand_path("chaingem/words", __dir__)
  %w[HELLO].each { |name| autoload name, File.join(dir, name.downcase) }
  autoload :Base, File.join(dir, "base")

  GREETING = HELLO + "!"

  def self.greet(who) = "#{GREETING} #{who}"
end
