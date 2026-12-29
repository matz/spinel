# spinatra/erb.rb -- the `erb` helper: a template of ERB for the body.
#
#   get("/pages/:id") do
#     @id = params["id"]
#     erb :page, locals: { title: "Hello" }
#   end
#
# The template is views/page.erb. It runs with the object of the request
# as self, in the way of Sinatra: it reads the instance variables of the
# block, and calls the helpers and the words of the framework. Each key
# of `locals` is a local of the template.
#
# views/layout.erb, when it is there, has the page around the template.
# It reads the text of the template from the local `content`, and has the
# locals of the template too.
#
# ERB runs a template with a `binding`. Spinel does not compile a binding,
# so `xpin compile --select` gives the call of `result(binding)` below to
# the interpreter. The compiled part reads the file and makes the Ruby
# source of the template, and the interpreter runs that source.

require "erb"
require_relative "../spinatra"

module Spinatra
  class Base
    @@views = "views"

    # the directory of the templates
    def self.views = @@views
    def self.views=(dir)
      @@views = dir
    end

    # the text of the template views/NAME.erb, in the layout
    def erb(name, locals: {}, layout: true)
      content = erb_text(File.read(File.join(Base.views, "#{name}.erb")), locals)
      page = File.join(Base.views, "layout.erb")
      return content unless layout && File.exist?(page)
      erb_text(File.read(page), locals.merge(content: content))
    end

    # The result of a template. No code runs after the template here, so
    # a local that the template writes changes no other result.
    def erb_text(text, locals)
      # One assignment at the head of the template makes the locals:
      # `title, tags, = locals.values_at(:title, :tags)`. It reads each
      # value first, so a key can have the name `locals` or `text`.
      keys = locals.keys
      head = keys.empty? ? "" : "<% #{keys.join(', ')}, = locals.values_at(#{keys.map(&:inspect).join(', ')}) %>"
      ERB.new(head + text, trim_mode: "-").result(binding)
    end
  end
end
