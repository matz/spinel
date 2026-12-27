# A class-body macro storing a local Array or Hash in an instance variable
# keeps its known value for a later class_eval in the same macro.
class MacroBase
  def self.save_arr(a)
    @a = a
    class_eval("def arr_val = #{@a.inspect}")
  end

  def self.save_hash(h)
    @h = h
    class_eval("def hash_val = #{@h.inspect}")
  end
end

class Sub < MacroBase
  save_arr([1, 2])
  save_hash({ k: 3 })
end

p Sub.new.arr_val, Sub.new.hash_val
