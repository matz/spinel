# A gem with a public method that the program does not call and that
# spinel refuses (Style.defaults=), next to an autoload of a path of the
# run. `xpin compile --select` asks spinel for a table of the methods of
# all classes, so spinel compiles that method too, and no rule takes its
# refusal. With `--ext-class Tablegem,Tablegem::Words`, the table has the
# modules around the places for the interpreter only, and spinel compiles
# the program.
module Tablegem
  module Words
    dir = File.expand_path("tablegem/words", __dir__)
    %w[HELLO].each { |name| autoload name, File.join(dir, name.downcase) }
  end

  def self.greet(who) = "#{Words::HELLO}, #{who}"

  class Style
    @@defaults = { width: 3, sign: "*" }

    class << self
      def defaults = @@defaults.dup

      def defaults=(options)
        @@defaults = defaults.merge(options)
      end
    end

    def line = Style.defaults[:sign] * Style.defaults[:width]
  end

  def self.rule = Style.new.line
end
