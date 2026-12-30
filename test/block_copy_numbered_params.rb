# A block written on a call that is split by the receiver's class, or by a
# computed name, is copied for each arm. The copy's _1, _2 and it, and those of
# a block or lambda inside it, are bound to the variables its body reads.
class Store
  def self.open(name, mode = "r") = yield(name, mode)
end

def lone(k, a) = k.open(a) { _1.path }
p lone(File, "/dev/null"), lone(Dir, ".")

def with_it(k, a) = k.open(a) { it.path }
p with_it(File, "/dev/null"), with_it(Dir, ".")

def two(k, a) = k.open(a) { [_1.class, _2] }
p two(File, "/dev/null"), two(Store, "s")

def inner_block(k, a) = k.open(a) { |x| [1, 2].map { _1 + 1 } + [x.class] }
p inner_block(File, "/dev/null"), inner_block(Store, "s")

def inner_lambda(k, a) = k.open(a) { |x| g = -> { [_1, _2] }; g.call(1, x.class) }
p inner_lambda(File, "/dev/null"), inner_lambda(Store, "s")

def inner_it(k, a) = k.open(a) { |x| g = -> { it.class }; g.call(x) }
p inner_it(File, "/dev/null"), inner_it(Store, "s")

# a computed name
def named(m, a) = [3, 1, 2].send(m) { _1 * a }
p named(:map, 2), named(:sort_by, -1), named(:min_by, -1)

def named_lambda(m, a) = [3, 1, 2].public_send(m) { |x| g = -> { _1 * a }; g.call(x) }
p named_lambda(:map, 2), named_lambda(:sort_by, -1)

# more blocks inside one another than a fixed table of 64 holds
def deep(k, a)
  r = []
  k.open(a) { |x| [69].each { |y69| [68].each { |y68| [67].each { |y67| [66].each { |y66| [65].each { |y65| [64].each { |y64| [63].each { |y63| [62].each { |y62| [61].each { |y61| [60].each { |y60| [59].each { |y59| [58].each { |y58| [57].each { |y57| [56].each { |y56| [55].each { |y55| [54].each { |y54| [53].each { |y53| [52].each { |y52| [51].each { |y51| [50].each { |y50| [49].each { |y49| [48].each { |y48| [47].each { |y47| [46].each { |y46| [45].each { |y45| [44].each { |y44| [43].each { |y43| [42].each { |y42| [41].each { |y41| [40].each { |y40| [39].each { |y39| [38].each { |y38| [37].each { |y37| [36].each { |y36| [35].each { |y35| [34].each { |y34| [33].each { |y33| [32].each { |y32| [31].each { |y31| [30].each { |y30| [29].each { |y29| [28].each { |y28| [27].each { |y27| [26].each { |y26| [25].each { |y25| [24].each { |y24| [23].each { |y23| [22].each { |y22| [21].each { |y21| [20].each { |y20| [19].each { |y19| [18].each { |y18| [17].each { |y17| [16].each { |y16| [15].each { |y15| [14].each { |y14| [13].each { |y13| [12].each { |y12| [11].each { |y11| [10].each { |y10| [9].each { |y9| [8].each { |y8| [7].each { |y7| [6].each { |y6| [5].each { |y5| [4].each { |y4| [3].each { |y3| [2].each { |y2| [1].each { |y1| [0].each { |y0| r << x.class } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } } }
  r
end
p deep(File, "/dev/null"), deep(Store, "s")
