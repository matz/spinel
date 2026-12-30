# A class macro that looks a conversion up in a constant table, and defines the methods that send it

# a model with typed attributes
module E1
  class Model
    TYPES = { integer: :to_i, string: :to_s, float: :to_f }.freeze
    def self.attribute(name, type = :string, default: nil)
      conv = TYPES.fetch(type)
      attribute_names << name
      define_method(name) { instance_variable_get("@#{name}") || default }
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", v.public_send(conv)) }
    end
    def self.attribute_names = (@attribute_names ||= [])
  end
  class User < Model
    attribute :id, :integer
    attribute :name
    attribute :score, :float, default: 1.5
  end
  u = User.new
  u.id = "12"; u.name = :bob
  p u.id, u.name, u.score, User.attribute_names
end

# from a subclass, with a table of the names seen
module E2
  class K
    T = { integer: :to_i, string: :to_s }.freeze
    def self.f(name, type = :string)
      conv = T.fetch(type)
      seen << name
      define_method(name) { |v| v.public_send(conv) }
    end
    def self.seen = (@seen ||= [])
  end
  class L < K
    f :c
    f :d, :integer
  end
  p L.new.c(3), L.new.d("4"), L.seen
end
