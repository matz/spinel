# a macro adds the names it is given to a list the class or a constant holds, then makes a method for each
class Model
  class << self
    def fields = @fields ||= []
    def options
      @options ||= {}
    end
    def field(*names, **opts)
      fields.concat(names)
      options.merge!(opts)
      names.each { |n| define_method("get_#{n}") { [n, self.class.fields.size] } }
    end
  end
end
class User < Model
  field :id, :name, null: false
  field :mail, unique: true
end
class Post < Model
  field :title
end
p User.new.get_id, User.new.get_mail, Post.new.get_title
p User.fields, User.options, Post.fields, Post.options, Model.fields

# through an attr_reader, and a store of the list itself
class Groups
  @groups = {}
  @all = []
  class << self
    attr_reader :groups, :all
    def group(kind, *names)
      groups[kind] = names
      all.append(*names)
      names.each { |n| define_method("#{n}?") { kind } }
    end
  end
  group :a, :x, :y
  group :b, :z
end
p Groups.new.x?, Groups.new.z?, Groups.groups, Groups.all

# into constants
class Events
  NAMES = []
  SETS = []
  OPTS = {}
  def self.event(*names, **opts)
    NAMES.concat(names)
    SETS << names
    OPTS.update(opts)
    names.each { |n| define_method("on_#{n}") { "#{n} of #{names.size}" } }
  end
  event :open, :close, once: true
  event :read
end
e = Events.new
p e.on_open, e.on_read, Events::NAMES, Events::SETS, Events::OPTS
Events::SETS[0] << :late
p e.on_close, Events::SETS
