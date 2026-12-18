# A gem with a constant whose value comes from a constant of an autoload
# of a path of the run. spinel does not know the type of that value, and
# it does not keep GREETING. `xpin compile --select` has no choice for
# such a program.
module Chaingem
  dir = File.expand_path("chaingem/words", __dir__)
  %w[HELLO].each { |name| autoload name, File.join(dir, name.downcase) }

  GREETING = HELLO + "!"

  def self.greet(who) = "#{GREETING} #{who}"
end
