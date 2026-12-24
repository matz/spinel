def eq(t = nil) = t.class
p eq(Time.at(0))
p method(:eq).call
