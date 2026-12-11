# A block_given? the program defines through define_method is called from a
# proc literal too, as it is outside one: define_method becomes a def only
# after the closure rewrite of block_given? has looked for the program's own.
class K
  define_method(:block_given?) { :custom }

  def run
    proc { block_given? }.call
  end
end
p K.new.run
p K.new.run {}
