# A block whose mixin is given an Array is left as written: an element may raise first. (CRuby raises NameError.)
Class.new { include [1.freeze(Missing)] }
