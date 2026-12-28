# A module body whose macros define singleton methods makes, between two of
# them, a call the compiler does not follow (a send of a name the run
# gives). The macro's own method is defined once, at the top of the file,
# and its name is written in no Symbol or String, so that call cannot have
# changed it, and the macros after the call are run.
module MaucMaker
  def table(name)
    singleton_class.send(:define_method, name) { |k| (@t ||= {})[[name, k]] }
    singleton_class.send(:define_method, "add_#{name}".intern) { |k, v| (@t ||= {})[[name, k]] = v }
  end
end

module MaucTools
  extend MaucMaker
  table(:pen)
  add_pen(:a, "lib")
  %w[one two].each do |k|
    add_pen(k.intern, k)
    p pen(k.intern).send(ARGV.empty? ? :upcase : :downcase)
  end
  table(:ink)
  add_ink(:b, 2)
end

p MaucTools.ink(:b), MaucTools.pen(:one), MaucTools.pen(:a), MaucTools.ink(:one)
