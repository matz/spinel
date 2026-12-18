# A gem that loads two of its files by a path that it makes when it runs:
# an autoload whose path is no literal. spinel compiles the line, and a
# binary of spinel alone then fails at a read of such a constant. With
# `xpin compile --select`, the interpreter runs the autoload, and each
# read of a constant that the program defines nowhere. The module of the
# autoload is in another module: each file opens the two again.
module Autogem
  module Words
    dir = File.expand_path("autogem/words", __dir__)
    %w[HELLO BYE].each { |name| autoload name, File.join(dir, name.downcase) }
  end

  def self.greet(who) = "#{Words::HELLO}, #{who}"

  def self.leave = Autogem::Words::BYE.upcase

  # spinel knows the path of this autoload when it compiles: the file is
  # a file of the program, and the class is one of the compiled part
  autoload :Mark, File.expand_path("autogem/mark", __dir__)

  def self.mark = Mark.new.to_s
end
