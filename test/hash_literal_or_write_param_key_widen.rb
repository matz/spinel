# A Symbol-keyed Hash literal stored with `||=` under a String key, and
# handed back to the same method as the Hash it stores into, takes a
# String key there: the literal is built as a Hash of any key, as an
# empty one stored into the same way is.
module Location
  class << self
    def root
      {}
    end

    def join(location, name)
      location[name] ||= { :name => name, :parent => location }
    end

    def resolve(location)
      location[:resolve] ||= location[:parent] ? "#{resolve(location[:parent])}/#{location[:name]}" : ''
    end
  end
end

r = Location.root
a = Location.join(r, "properties")
b = Location.join(a, "name")
c = Location.join(b, "type")
p Location.resolve(c)
p Location.join(a, "name").equal?(b)
p a.keys
