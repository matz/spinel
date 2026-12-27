# A class-body macro whose loop runs the program's own Array#each.
class Array
  def each
    i = size
    yield self[i -= 1] while i > 0
    self
  end
end
class Module
  def shared_reader(*syms, default: nil)
    syms.each do |sym|
      raise NameError.new("invalid attribute name: #{sym}") unless /\A[_A-Za-z]\w*\z/.match?(sym)
      class_eval("def self.#{sym} = @@#{sym}")
      class_variable_set("@@#{sym}", default)
    end
  end
end

module M
  shared_reader :a, :b, default: 1
end
p M.a
