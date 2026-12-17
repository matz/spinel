# Data converts positionals to member keywords only at its builtin
# constructor. Each of new and [] can be overridden independently.
Parcel = Data.define(:items) do
  def initialize(items:)
    super(items: items)
  end
end

p Parcel.new([1]).items
def Parcel.new(items)
  items << :new
end
p Parcel.new([[2], []])
p Parcel[[3]].items

def Parcel.[](items)
  items << :index
end
p Parcel[[[4], []]]
p Parcel.new([[5], []])
