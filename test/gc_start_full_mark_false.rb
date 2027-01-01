# GC.start(full_mark: false) runs a minor collection; GC.start and
# full_mark: true a major one. The counts are CRuby's GC.stat keys.
def counts = [GC.stat(:major_gc_count), GC.stat(:minor_gc_count)]

GC.start
major, minor = counts
GC.start(full_mark: false)
puts "minor: no major run #{counts[0] == major}, a minor run #{counts[1] > minor}"

major, = counts
GC.start
puts "plain: a major run #{counts[0] == major + 1}"
GC.start(full_mark: true)
puts "full_mark true: a major run #{counts[0] == major + 2}"

# a falsy value computed at run time, the keywords evaluated in source order
order = []
gen = nil
major, = counts
GC.start(immediate_sweep: (order << :a; true), full_mark: (order << :b; gen),
         immediate_mark: (order << :c; true))
puts "nil: no major run #{counts[0] == major}"
p order

# a young object an old holder keeps survives the minor collection
holder = []
GC.start
holder << "young" + "!"
GC.start(full_mark: false)
puts holder[0]
