# A gem that loads two of its files by a path that it makes when it runs:
# an autoload whose path is no literal. spinel compiles the line, and a
# binary of spinel alone then fails at a read of such a constant. With
# `xpin compile --select`, the interpreter runs the autoload, and each
# read of a constant that the program defines nowhere.
module Autogem
  dir = File.expand_path("autogem/words", __dir__)
  %w[HELLO BYE].each { |name| autoload name, File.join(dir, name.downcase) }

  def self.greet(who) = "#{HELLO}, #{who}"

  def self.leave = Autogem::BYE.upcase
end
