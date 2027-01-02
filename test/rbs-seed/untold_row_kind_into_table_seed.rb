# spinel: rbs-seed-run
# An `Array[Array[String]]` seed met a row the analysis could not tell the kind of: an Array filled with a boxed value's
# `to_s`, and a row read back through a local a guard leaves boxed. Neither is a row of another kind.
class Policy
  def initialize
    @names = []
    @values = []
  end

  def values = @values

  def set_raw(name, raw)
    strs = []
    raw.each do |item|
      if item.is_a?(String)
        strs << item.to_s
      elsif item.is_a?(Symbol)
        strs << item.to_s
      else
        strs << ""
      end
    end
    i = @names.index(name) || -1
    if i < 0
      @names << name
      @values << strs
    else
      @values[i] = strs
    end
    self
  end

  def []=(name, value)
    @names << name
    @values << value
  end

  def drop(targets)
    kept = []
    @names.each_with_index do |n, idx|
      cols = @values[idx]
      hit = false
      j = 0
      while j < cols.length
        hit = true if targets.include?(cols[j])
        j += 1
      end
      kept << cols unless hit
    end
    @values = kept
    self
  end
end

pol = Policy.new
pol.set_raw("script", ["self", :https, 3])
pol["img"] = ["data"]
pol["font"] = [:blob, "x"].map(&:to_s)
p pol.values
pol.set_raw("script", [:none])
p pol.values, pol.values[0][0].upcase
pol.drop(["data"])
p pol.values, pol.values.map(&:length)
pol.values[0] << "late"
p pol.values.first
