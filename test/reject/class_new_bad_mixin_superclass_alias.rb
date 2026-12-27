# The superclass is Class by another name, which raises ahead of the block. (CRuby raises TypeError: can't make subclass of Class.)
Base = Class
Class.new(Base) { include 3 }
