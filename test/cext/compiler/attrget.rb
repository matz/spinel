require_relative "attrget"
class Entry
  attr_writer :data

  def data
    :reader
  end
end
entry = Entry.new
p AttrGet.read(entry)
entry.data = false
p AttrGet.read(entry)
entry.data = "value"
GC.start
p AttrGet.read(entry), entry.data
