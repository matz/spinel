require_relative "modtype"
module OwnModule
end
[Process, GC, ObjectSpace, Marshal, Signal, Math, Kernel, Comparable, OwnModule, String, "text"].each do |object|
  p ModType.module?(object)
end
