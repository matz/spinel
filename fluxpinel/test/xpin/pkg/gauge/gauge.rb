# gauge.rb -- a package whose methods call the C code of sp_gauge.c.

module GaugeExt
  ffi_func :sp_gauge_scale, [:int, :int], :int
  ffi_func :sp_gauge_label, [:str, :int], :str
end

class Gauge
  def initialize(name)
    @name = name
    @value = 0
  end

  def add(n)
    @value = GaugeExt.sp_gauge_scale(n, 2) + @value
    self
  end

  def value
    @value
  end

  def label
    GaugeExt.sp_gauge_label(@name, @value)
  end
end
