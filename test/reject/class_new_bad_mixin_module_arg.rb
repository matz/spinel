# Module.new takes no argument, which raises ahead of the block. (CRuby raises ArgumentError.)
Module.new(Object) { include 3 }
