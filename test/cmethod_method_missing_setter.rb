# An assignment through a class method no class defines, `K.x = v`, reaches
# the class's own method_missing with `:x=` and v, as CRuby's does, and the
# assignment answers v, not what the hook answers.
class K
  def self.store = (@store ||= {})
  def self.method_missing(name, *args)
    s = name.to_s
    if s.end_with?("=")
      store[s.chomp("=").to_sym] = args[0]
      :hook_value
    elsif store.key?(name)
      store[name]
    else
      super
    end
  end
end

class Sub < K
end

K.readline_line = "abc"
p K.readline_line
p(K.readline_line = "def")
x = (K.other = 7)
p x
p K.other
Sub.deep = [1, 2]
p Sub.deep
p(K.a = K.b = 3)
p K.a
begin
  K.missing
rescue NoMethodError => e
  puts e.message
end
