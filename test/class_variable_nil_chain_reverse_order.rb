# Class variables that take their nil from the next one down, written in
# reverse order, by assignment and by class_variable_set: one slot flips per
# round of the nilable marking, so the rounds follow the slot count
class Chain
  @@a0 = 0
  @@a1 = 0
  @@a2 = 0
  @@a3 = 0
  @@a4 = 0
  @@a5 = 0
  @@a6 = 0
  @@a7 = 0
  @@a8 = 0
  @@a9 = 0
  @@a10 = 0
  @@a11 = 0
  def self.copy
    @@a0 = @@a1
    @@a1 = @@a2
    @@a2 = @@a3
    @@a3 = @@a4
    @@a4 = @@a5
    @@a5 = @@a6
    @@a6 = @@a7
    @@a7 = @@a8
    @@a8 = @@a9
    @@a9 = @@a10
    @@a10 = @@a11
    @@a11 = nil
    @@a0
  end
  def self.set
    class_variable_set(:@@a0, @@a1)
    class_variable_set(:@@a1, @@a2)
    class_variable_set(:@@a2, @@a3)
    class_variable_set(:@@a3, @@a4)
    class_variable_set(:@@a4, @@a5)
    class_variable_set(:@@a5, @@a6)
    class_variable_set(:@@a6, @@a7)
    class_variable_set(:@@a7, @@a8)
    class_variable_set(:@@a8, @@a9)
    class_variable_set(:@@a9, @@a10)
    class_variable_set(:@@a10, @@a11)
    class_variable_set(:@@a11, nil)
    @@a0
  end
end
p Chain.copy
p Chain.set
