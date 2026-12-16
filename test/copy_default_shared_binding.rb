# spinel: gc-stress
class Hook
  def initialize_copy(original, n = 1, change = -> { n = 2 })
    change.call
    p n
  end
end

Hook.new.dup
Hook.new.clone
[Hook.new, 1][0].clone
