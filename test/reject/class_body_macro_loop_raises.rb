# A class-body macro given a name it raises for, after a name it does not.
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
  shared_reader :ok, :"1a"
end
p M.ok
