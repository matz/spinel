# The same for an instance variable's empty [] handed to the helper.
def keep(list)
  list << 1
  $kept = list
end

class Box
  def initialize
    @items = []
  end

  def run
    keep(@items)
    $kept << "s"
    p @items
  end
end

Box.new.run
