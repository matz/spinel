# A Regexp read from a Hash in each calls its own source, options and
# names when a class of the program has a reader or a method of the same
# name.
class Route
  attr_reader :source

  def initialize(source, constraints)
    @source = source
    constraints.each do |name, re|
      p [name, re.source, re.options, re.names]
    end
  end
end

class Flags
  def options = :flags
  def names = %w[a b]
end

Route.new("/a/:id", {id: /\d+/, slug: /(?<w>[a-z]+)/i})
p Route.new("/b", {}).source
p Flags.new.options, Flags.new.names
