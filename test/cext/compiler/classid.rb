require_relative "classid"
p ClassId.known(String)
p ClassId.known(Array)
p ClassId.known(Integer)
p ClassId.known(StandardError)
p ClassId.known(Hash)
GC.start
p ClassId.same(String, "s")
p ClassId.same(Integer, 1)
p ClassId.same(Array, [1])
p ClassId.same(Time, Time.at(0))
p ClassId.same(Time, 1)
