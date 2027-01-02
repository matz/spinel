class Base
  def self.default_options(options)
    define_method(:default_options) { super().merge(options) }
  end
  def default_options = { a: 1 }
  def options = default_options.merge(z: 0)
end
