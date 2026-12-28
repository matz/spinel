# A module extended onto another defines singleton methods there by names it
# is handed: through `singleton_class.send(:define_method, ...)`, a name
# made with String#intern, one definition made only where the extender does
# not respond to it yet, and blocks that call a builtin class.
module MreRegistry
  def registry(name)
    unless respond_to?(:registries)
      singleton_class.send(:define_method, :registries) do
        @registries ||= Hash.new { |h, k| h[k] = {} }
      end
    end
    singleton_class.send(:define_method, name) do |key|
      registries[name][key]
    end
    singleton_class.define_method("add_#{name}".intern) do |key, *args, &block|
      registries[name][key] = args.first || block
    end
  end

  def once(name)
    define_singleton_method(name) { [name, 1] } unless respond_to?(name)
  end
end

module MreConverter
  extend MreRegistry

  registry(:highlighter)
  registry(:math)

  add_highlighter(:none, "none")
  add_highlighter(:twice) { |x| x * 2 }

  def self.fixed = "its own"
  once(:fixed)
  once(:name)
  once(:puts)
  once(:made)
  once(:made)
end

MreConverter.add_math(:tex, 3)
p MreConverter.highlighter(:none), MreConverter.highlighter(:twice).call(4)
p MreConverter.math(:tex), MreConverter.math(:none)
p MreConverter.registries.keys
p MreConverter.respond_to?(:add_math), MreConverter.respond_to?(:add_other)
p MreConverter.fixed, MreConverter.name, MreConverter.puts, MreConverter.made

class MreFactory
  def self.make(name)
    singleton_class.send(:define_method, name) { |x = 1| [name, x, self] }
    self.singleton_class.public_send(:define_method, :last_made) { name }
  end
  make(:first)
end
p MreFactory.first, MreFactory.first(2), MreFactory.last_made
