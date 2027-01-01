require_relative "constid"
GC.start
p ConstId::TEXT, ConstId::PRESENT, ConstId::TEXT.equal?(ConstId::SAME)
