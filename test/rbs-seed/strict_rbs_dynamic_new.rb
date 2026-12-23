# spinel: rbs-seed-check
# The bundled json's decimal_class path builds `dc.new(v)` on a class held
# in a variable, which binds v to every initialize that takes one argument
# (bind_dynamic_new_initializers): with the bundled sqlite3 loaded too, that
# reaches StrictDynNewJob#initialize, seeded Integer. Should the call ever
# reach it, the conversion raises where it runs; --strict-rbs must not
# refuse the program over it, and the seed holds for the call that names
# the class.
require "sqlite3" if defined?(STRICT_DYN_NEW_SQLITE)
require "json"

class StrictDynNewJob
  attr_reader :id

  def initialize(id, up: nil, &block)
    @id = id
  end
end

puts StrictDynNewJob.new(7).id
