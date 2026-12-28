# --ext-class fixture: the host copies an object it holds (sp_poly_dup), so
# the program hands it the copy hook, though no call of the program copies
# one: Basket's own initialize_copy, the one Crate takes from a module, and
# Tray's, which a reopening adds once a Tray exists.
module ExtCopy
  class Basket
    attr_reader :items

    def initialize(items) = @items = items

    def initialize_copy(orig)
      @items = orig.items.dup
    end
  end

  module Fresh
    def initialize_copy(_orig)
      @n = 0
    end
  end

  class Crate
    include Fresh

    def initialize = @n = 1
    def count = @n
  end

  class Tray
    def initialize = @n = 1
    def count = @n
  end
  FIRST = Tray.new
  class Tray
    def initialize_copy(_orig)
      @n = 2
    end
  end

  #: () -> Basket
  def self.basket = Basket.new([1, 2])

  #: () -> Crate
  def self.crate = Crate.new

  #: () -> Tray
  def self.tray = Tray.new
end
