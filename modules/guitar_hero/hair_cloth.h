// An imported character's moving hair: a Warriors of Rock cloth file (.clt) made from the character's own converted
// skin and skeleton (character_import.cpp). Our own design (its Python prototype is hair_clt.py, which this follows
// step by step). Errors are thrown as std::runtime_error.

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "gh_models.h"
#include "hair_find.h"

namespace gh {

// A skin's cloth control node (0x60 bytes): one per cloth piece, as WoR's skins with cloth have (Gh5SkinToWor's
// extra nodes); `control` the piece's control key (Control_Hair, Control_Torso, Control_Leg).
std::vector<uint8_t> ClothControlNode(uint32_t control);
std::vector<uint8_t> HairControlNode();

// The capsules the cloth collides with (the definitions' cloth_coll_skeleton).
extern const char* const kHairCollisionSkeleton;

struct HairCloth {
  std::vector<uint8_t> clt;      // empty: nothing of the character moves
  std::string report;
  std::vector<uint32_t> controls;  // the pieces' control keys, in the file's order (the skin's nodes)
  std::string collision_bones;     // the definitions' cloth_coll_bones: "Control_Hair:Bone_Head,...;Control_Torso:..."
};
// The .clt for a WoR skin (its meshes in the order the converted skin has them) and its guitar skeleton: up to three
// pieces. Control_Hair over the vertices weighted to the accessory bones whose chains hang from the head; with
// `clothes`, Control_Torso and Control_Leg over the chains hanging from the torso, the arms and the legs that carry
// clothes (30 vertices at least, a quarter of them at 0.5 or more on the chain). Particles from the vertices every
// 2.5 cm, pinned on the scalp (hair) or where the vertex is mostly on the body (clothes); edges to their neighbours,
// and across a particle between two about in line with it, which keep a lock from folding;
// a wall box a free particle; each vertex wrapped on 3 particles near it. A mesh moves with one piece only.
//
// `hair_follows_head`: no wall on the torso for the hair. A wall keeps its particle on one side of its body bone, so the
// ends of long hair, walled on the chest and the collars, stayed there while a singer's head turned (Ozzy's up to 83
// degrees in Crazy Train) and the hair stretched into spikes. Those particles are thicker instead (3 cm), for the body's
// collision capsules to keep them out; and a wall of the head's that would push its particle more than 2 cm as the
// piece starts is left out.
//
// `pin_at_face`: a group of hair particles that reaches no scalp pin is pinned where it touches the face (within 2 cm of
// it): a beard at the chin, a dreadlock at its root. Without it such a group hangs from the nearest hair by one edge:
// Zakk Wylde's whole beard (87 particles) by one of 18 cm to the back of his head, so it stretched and bounced about. A
// group that touches no face (hair ends lying on the back) is joined as before.
//
// `own_joints`: GH III's way of hanging things (Gh3AccessoriesToWor): 15 bones a character, one or two for each
// pendant, strap or lock, where WoR's family hangs whole coats from a few chains. So each chain says by itself whether it
// moves (12 vertices), the clothes are one piece (a mesh moves with one only), and a group of particles without a pin is
// held at the joint of its chain, as an arm's always is: the joint is where GH III's own bone swings from, and without it
// a studded belt hung from a single particle.
//
// `back_stays`: the hair behind the neck stays behind it. With `hair_follows_head` alone nothing kept it there: when a
// character bowed its head, a long bob went round the neck and hung under the chin like a beard (GH III's Casey). Its
// particles without a wall of the head's get one on the neck, a plane 2 cm behind the joint; none is pushed as the piece
// starts, and they move freely behind it.
HairCloth MakeHairCloth(std::span<const uint8_t> wor_skin, const Skeleton& skeleton, bool clothes = true,
                        bool hair_follows_head = false, bool pin_at_face = false, bool own_joints = false,
                        bool back_stays = false);

// The same for a skin whose hair hangs from no bone of its own (the community's characters): one Control_Hair piece over
// the vertices FindHair found. Their meshes are coarse (particles farther apart than 4.75 cm), so the mesh's own edges
// link them too, and each particle to its neighbor's neighbor in line, without which a lock folds. What is within 3 cm of
// the scalp or above the eyes is held to the head: a lock hangs from there, and a cap's brim, spiked hair or an animal's
// ears stay as they are. No wall on the torso (`hair_follows_head`). A vertex the head alone moves gets no record. The
// particles are spaced wider when there would be over 800, or the file would pass 320 KB, what a full body has for it
// (xen_clt_budget). Empty, with why, when less than 20 particles or nothing 5 cm off the scalp would move.
HairCloth MakeFoundHairCloth(std::span<const uint8_t> wor_skin, const Skeleton& skeleton, const FoundHair& found);

// A WoR skin's vertices on the accessory bones (Bone_ACC_*: hair, coats) hung from the body bone their chain hangs from
// instead (the skinning groups' bone indices; every vertex, weight and offset stays). Without a track of its own an
// accessory bone follows that bone, so nothing changes; but 17 World Tour animations of singers (S_crazy_holdmic_..., in
// Crazy Train, Mr. Crowley and more; two of them also in GH Metallica's songs) move those bones up to 180 degrees and a
// metre off the head, and the rigid share of Ozzy's hair went with them. The cloth moves the hair here, never those
// bones. After MakeHairCloth, which finds the hair by them.
void HoldAccessoryBones(std::vector<uint8_t>& wor_skin, const Skeleton& skeleton);

}  // namespace gh
