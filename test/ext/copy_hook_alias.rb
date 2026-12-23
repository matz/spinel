# --ext-class fixture: a private method that an alias names initialize_copy,
# for a copy that the host makes (no other class here has a copy hook).
module ExtCopyAlias
  class Tray
    attr_reader :items

    def initialize = @items = [1]

    def copy_from(orig)
      @items = orig.items.dup
    end
    private :copy_from
    alias initialize_copy copy_from
  end

  #: () -> Tray
  def self.tray = Tray.new
end
