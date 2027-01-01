# A superclass written as a call whose method answers `self`, as a Rails
# migration's `class CreatePosts < ActiveRecord::Migration[7.1]` has it: the
# class inherits the class the method is called on.
module ActiveRecord
  class Migration
    def self.[](_version) = self
    def self.for(_kind, _name)
      self
    end
    class << self
      def plain = self
    end
    def title = "migration"
    def self.run = new.title
    def self.inherited(k)
      (@made ||= []) << k.name
      super
    end
    def self.made = @made
  end

  class Later < Migration
    def title = "later"
  end
end

module Db
  class CreatePosts < ActiveRecord::Migration[7.1]
    def title = "posts, " + super
  end
end
class CreateTags < ActiveRecord::Migration["7.1"]
end
class CreateUsers < ActiveRecord::Migration.for(:users, nil)
end
class CreateNotes < ActiveRecord::Migration.plain
end
# the method is inherited, and self is the class it is called on
class CreateFiles < ActiveRecord::Later.for(:files, 1)
end

p Db::CreatePosts.run, CreateTags.run, CreateUsers.run, CreateNotes.run, CreateFiles.run
p Db::CreatePosts.superclass, CreateTags.superclass, CreateFiles.superclass
p CreateFiles.ancestors.take(3)
p CreateTags.new.is_a?(ActiveRecord::Migration)
p ActiveRecord::Migration.made, ActiveRecord::Later.made

# the method itself is called as before
p ActiveRecord::Migration[8.0].equal?(ActiveRecord::Migration)
p CreateTags[7.0], CreateTags.public_send([:for][0], 1, 2)
