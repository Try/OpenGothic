#pragma once

#include <zenkit/Mesh.hh>

#include <Tempest/Matrix4x4>
#include <memory>
#include <limits>

class btTriangleIndexVertexArray;
class btCollisionShape;
class btCollisionObject;
class btRigidBody;
class btVector3;

class PhysicMeshShape;
class PhysicVbo;
class PackedMesh;
class Skeleton;
class Bounds;

class World;
class Bullet;
class Npc;
class Item;
class Interactive;
class DbgPainter;

class CollisionWorld;

class DynamicWorld final {
  private:
    struct HumShape;
    struct NpcBody;
    struct NpcBodyList;
    struct BulletsList;
    struct BBoxList;

  public:
    static constexpr float gravityMS   = 9.8f; // meters per second^2
    static constexpr float gravity     = gravityMS*100.f/(1000.f*1000.f); // centimeters per milliseconds^2
    static constexpr float bulletSpeed = 3; // centimeters per milliseconds
    static constexpr float spellSpeed  = 1; // centimeters per milliseconds

    // Immutable collision data of the level mesh, which can be moved into a reload of the same level
    struct Land final {
      Land();
      Land(const Land&)=delete;
      ~Land();

      std::vector<std::string>          sectors;
      // PhysicVbo references this vector, so Land is moved only by pointer
      std::vector<btVector3>            vbo;
      std::unique_ptr<PhysicVbo>        landMesh;
      std::unique_ptr<btCollisionShape> landShape;
      std::unique_ptr<PhysicVbo>        waterMesh;
      std::unique_ptr<btCollisionShape> waterShape;
      };

    DynamicWorld(World *world, const zenkit::Mesh& mesh);
    DynamicWorld(World *world, std::unique_ptr<Land> land);
    DynamicWorld(const DynamicWorld&)=delete;
    ~DynamicWorld();

    std::unique_ptr<Land> takeLand();

    enum Category {
      C_Null      = 1,
      C_Landscape = 2,
      C_Water     = 3,
      C_Object    = 4,
      C_Ghost     = 5,
      C_Item      = 6,
      C_Movable   = 7,
      };

    enum PtrType {
      P_Null,
      P_Item,
      P_Interactive,
      P_Editor
      };

    enum MoveCode : uint8_t {
      MC_Fail,
      MC_OK,
      MC_Skip,
      MC_Partial,
      };

    struct CollisionTest {
      Tempest::Vec3 partial = {};
      Tempest::Vec3 normal  = {};
      bool          preFall = false;

      Interactive*  vob     = nullptr;
      Npc*          npc     = nullptr;
      float         npcCol  = 0;
      bool          landCol = false;
      };

    struct NpcItem {
      public:
        NpcItem()=default;
        NpcItem(DynamicWorld* owner, NpcBody* obj):owner(owner),obj(obj){}
        NpcItem(NpcItem&& it):owner(it.owner),obj(it.obj){it.obj=nullptr;}
        ~NpcItem();

        NpcItem& operator = (NpcItem&& it){
          std::swap(owner,it.owner);
          std::swap(obj,it.obj);
          return *this;
          }

        void  setPosition(const Tempest::Vec3& pos);
        const Tempest::Vec3& position() const;

        void  setRotation(float a);

        void  setScale(const Tempest::Vec3& sz);

        void  debugDraw(DbgPainter& p) const;

        void  setEnable(bool e);
        void  setUserPointer(void* p);

        auto  center()  const -> Tempest::Vec3;
        float centerY() const;
        auto  centerAsym()  const -> Tempest::Vec3;
        float groundOffset() const;
        float radiusXZ() const;

        bool  testMove(const Tempest::Vec3& to, CollisionTest& out);
        bool  testMove(const Tempest::Vec3& to, const Tempest::Vec3& from, CollisionTest& out);
        auto  tryMove (const Tempest::Vec3& to, CollisionTest& out) -> DynamicWorld::MoveCode;

        bool  hasCollision() const;

      private:
        DynamicWorld*       owner  = nullptr;
        NpcBody*            obj    = nullptr;

        auto  implTryMove    (const Tempest::Vec3& dp, const Tempest::Vec3& pos0, CollisionTest& out) -> DynamicWorld::MoveCode;
        void  implSetPosition(const Tempest::Vec3& pos);

      friend class DynamicWorld;
      };

    struct Item {
      public:
        Item()=default;
        Item(DynamicWorld* owner, btCollisionObject* obj, btCollisionShape* shp):owner(owner),obj(obj),shp(shp){}
        Item(Item&& it):owner(it.owner),obj(it.obj),shp(it.shp){ it.obj=nullptr; it.shp=nullptr; }
        ~Item();

        Item& operator = (Item&& it){
          std::swap(owner,it.owner);
          std::swap(obj,  it.obj);
          std::swap(shp,  it.shp);
          return *this;
          }

        void setObjMatrix(const Tempest::Matrix4x4& m);
        void setItem(::Item* it);
        void setInteractive(Interactive* it);
        void setPayloadPtr(void* ptr);
        bool isEmpty() const { return obj==nullptr; }

      private:
        DynamicWorld*       owner  = nullptr;
        btCollisionObject*  obj    = nullptr;
        btCollisionShape*   shp    = nullptr;
      };

    struct RayLandResult {
      Tempest::Vec3           v={};
      Tempest::Vec3           n={};
      Tempest::Vec3           surfaceNormal={};
      zenkit::MaterialGroup   mat    = zenkit::MaterialGroup::UNDEFINED;
      bool                    hasCol = false;
      bool                    movable     = false; // hit a mover: ground may change while npc stands still
      float                   hitFraction = 0;

      const char*             sector = nullptr;
      Interactive*            vob    = nullptr;
      void*                   uptr   = nullptr;
      };

    struct RayWaterResult {
      float               wdepth  = 0.f;
      bool                hasCol = false;
      };

    struct RayCamResult {
      int                 waterCol = 0;
      };

    struct RayQueryResult : RayLandResult {
      Npc* npcHit = nullptr;
      };

    struct BulletCallback {
      virtual ~BulletCallback()=default;
      virtual void onStop(){}
      virtual void onMove(){}
      virtual void onCollide(zenkit::MaterialGroup matId){(void)matId;}
      virtual bool onCollide(Npc& other){(void)other; return true; }
      };

    struct BulletBody final {
      public:
        BulletBody(DynamicWorld* wrld, BulletCallback* cb);
        BulletBody(BulletBody&&);

        void  setSpellId(int spl);
        void  setEffect();
        void  setTargetRange(float tgRange);

        void  move(const Tempest::Vec3& to);
        void  setPosition  (const Tempest::Vec3& pos);
        void  setDirection (const Tempest::Vec3& dir);
        float pathLength() const;
        void  addPathLen(float v);

        float               speed()       const { return dirL; }
        float               targetRange() const { return tgRange; }
        Tempest::Vec3       position()    const { return pos; }
        Tempest::Vec3       direction()   const { return dir; }
        Tempest::Matrix4x4  matrix()      const;
        bool                isSpell()     const { return spl!=std::numeric_limits<int>::max(); }
        bool                isEffect()    const { return effect; }
        int                 spellId()     const { return spl; }

        void                addHit() { hitCnt++; }
        int                 hitCount()    const { return hitCnt; }

      private:
        DynamicWorld*       owner = nullptr;
        BulletCallback*     cb    = nullptr;

        Tempest::Vec3       pos={};
        Tempest::Vec3       lastPos={};

        Tempest::Vec3       dir={};
        float               dirL=0.f;
        float               totalL=0.f;
        int                 spl=std::numeric_limits<int>::max();
        bool                effect  = false;
        int                 hitCnt  = 0;
        float               tgRange = 0;

      friend class DynamicWorld;
      };

    struct BBoxCallback {
      BBoxCallback() = default;
      virtual ~BBoxCallback()=default;
      virtual void onCollide(BulletBody& other){(void)other;}
      };

    struct BBoxBody final {
      public:
        BBoxBody() = default;
        BBoxBody(DynamicWorld* wrld, BBoxCallback* cb, const zenkit::AxisAlignedBoundingBox& bbox);
        BBoxBody(DynamicWorld* wrld, BBoxCallback* cb, const Tempest::Vec3& pos, float R);
        BBoxBody(BBoxBody&& other);
        ~BBoxBody();

        BBoxBody& operator=(BBoxBody&& other);

      private:
        DynamicWorld*       owner = nullptr;
        BBoxCallback*       cb    = nullptr;

        btCollisionShape*   shape = nullptr;
        btRigidBody*        obj   = nullptr;

      friend class DynamicWorld;
      };

    RayLandResult  landRay      (const Tempest::Vec3& from, float maxDy=0) const;
    RayLandResult  landSweep    (const Tempest::Vec3& from, float R, float maxDy) const;
    RayWaterResult waterRay     (const Tempest::Vec3& from, float stepHeight) const;
    RayCamResult   cameraRay    (const Tempest::Vec3& from, const Tempest::Vec3& to) const;

    RayLandResult  ray          (const Tempest::Vec3& from, const Tempest::Vec3& to) const;
    RayLandResult  sweep        (const Tempest::Vec3& from, const Tempest::Vec3& to, float R) const;
    RayQueryResult rayNpc       (const Tempest::Vec3& from, const Tempest::Vec3& to, const Npc* except) const;
    float          soundOclusion(const Tempest::Vec3& from, const Tempest::Vec3& to) const;

    NpcItem        addGhostObj  (const Skeleton* src);
    Item           addStaticObj (const PhysicMeshShape *src, const Tempest::Matrix4x4& m);
    Item           addMovableObj(const PhysicMeshShape *src, const Tempest::Matrix4x4& m);
    Item           addDynamicObj(const Tempest::Matrix4x4& pos, const Bounds& bbox, zenkit::MaterialGroup mat);

    BulletBody*    bulletObj(BulletCallback* cb);
    BBoxBody       bboxObj(BBoxCallback* cb, const zenkit::AxisAlignedBoundingBox& bbox);
    BBoxBody       bboxObj(BBoxCallback* cb, const Tempest::Vec3& pos, float R);

    void           tick(uint64_t dt);

    void           deleteObj(BulletBody* obj);

    static float   materialFriction(zenkit::MaterialGroup mat);
    static float   materialDensity (zenkit::MaterialGroup mat);

    static float   rayBox(const Tempest::Vec3& orig, const Tempest::Vec3& dir, const float TMax,
                          const Tempest::Matrix4x4& obj, const Tempest::Vec3& min, const Tempest::Vec3& max,
                          const float padd = 0.f);
    static float   rayBox(const Tempest::Vec3& orig, const Tempest::Vec3& dir, const float TMax,
                          const Tempest::Vec3& min, const Tempest::Vec3& max,
                          const float padd = 0.f);

    std::string_view validateSectorName(std::string_view name) const;

  private:
    enum ItemType : uint8_t {
      IT_Static,
      IT_Movable,
      IT_Dynamic,
      };
    Item           createObj(btCollisionShape* shape, bool ownShape, const Tempest::Matrix4x4& m,
                             float mass, float friction, ItemType type);


    void           moveBullet(BulletBody& b, const Tempest::Vec3& dir, uint64_t dt);
    RayWaterResult implWaterRay(const Tempest::Vec3& from, const Tempest::Vec3& to, float stepHeight) const;
    bool           hasCollision(const NpcItem &it, CollisionTest& out);

    std::unique_ptr<CollisionWorld>    world;

    std::unique_ptr<Land>              land;
    std::unique_ptr<btRigidBody>       landBody;
    std::unique_ptr<btRigidBody>       waterBody;

    std::unique_ptr<NpcBodyList>       npcList;
    std::unique_ptr<BulletsList>       bulletList;
    std::unique_ptr<BBoxList>          bboxList;

    static const float                 worldHeight;
  };
