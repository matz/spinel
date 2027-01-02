# A class's own `new` that takes a block (here through `...`) is spliced
# into its caller; called for a subclass, it allocates the subclass, which
# the local typed for the class that defines `new` holds (nokogiri's
# DocumentFragment.parse and new, from HTML4::DocumentFragment).
class Doc; end
class Frag
  class << self
    def parse(tags, options_ = 1, options: options_, &block)
      new(Doc.new, tags, options: options, &block)
    end

    def new(document, ...)
      instance = allocate
      instance.send(:initialize, document, ...)
      instance
    end
  end

  def initialize(document, tags = nil, options: 0)
    @document = document
    @tags = tags
    @options = options
  end
  attr_reader :tags, :options
end

class HFrag < Frag
  def initialize(document, tags = nil, encoding = nil, options: 2)
    super(document, tags, options: options)
    @encoding = encoding
  end
  attr_reader :encoding
end

f = Frag.parse("<a/>")
p [f.class, f.tags, f.options]
h = HFrag.parse("<b/>", 5)
p [h.class, h.tags, h.options, h.encoding]
h2 = HFrag.new(Doc.new, "x", "utf-8", options: 7)
p [h2.class, h2.tags, h2.options, h2.encoding]
