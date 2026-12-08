# A RUBY_ENGINE guard is folded beside an eval text that compares with `==`
# (Active Support's delegation.rb runs `owner.module_eval` on a text with
# `name == :marshal_dump`): the text defines no `==`, so String#== is as it is
class String
  def camelize = capitalize
  alias_method :camelcase, :camelize
end

class Box
  def self.install(owner)
    owner.module_eval <<~RUBY
      def marshal?(name)
        name == :marshal_dump
      end
    RUBY
  end
end

class Object
  if RUBY_ENGINE == "spinel"
    def probe(name, &block)
      raise NotImplementedError, "probe #{name}"
    end
  else
    def probe(name, &block)
      singleton_class.send(:define_method, name) { |*a| super(*a) }
      block.call(self)
    end
  end
end

m = ARGV.empty? ? :respond_to? : :probe
p "ab".camelcase, Object.new.send(m, :x)
