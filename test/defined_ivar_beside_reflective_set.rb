# `defined? @w` on an ivar nothing has set yet, in a program where another
# class writes its own ivars by a computed name (instance_variable_set with
# a name built at run time): the computed write can reach that class alone,
# so this class's ivar keeps its assigned flag and the lazy initialization
# runs. It answered "instance-variable" for the unset slot, as if every
# class's ivars could have been written reflectively, and the slot stayed nil.
class Lazy
  def width
    compute unless defined? @width
    @width
  end

  def compute = (@width = 3)
end

class Config
  def set(name, value) = instance_variable_set(name, value)
  def get(name) = instance_variable_get(name)
end

cfg = Config.new
cfg.set(:"@#{%w[mode].first}", "emacs")
p cfg.get(:@mode)
p Lazy.new.width
p Lazy.new.width.class
lz = Lazy.new
p(defined?(lz.instance_variable_get(:@width)))
p lz.instance_variable_defined?(:@width)
p lz.width, lz.instance_variable_defined?(:@width)
