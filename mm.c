//This file will contain the four methods that we will be working on 
//for p3
//CS 3214
//Spring 2025
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include <stdint.h>
#include <stddef.h> 
#include "mm.h"
#include "memlib.h"
#include "config.h"

#define totalBins 20
#define minBlockSize 48 //The min block that includes both the pointers, header, and aligned
#define wordSize 8 //total size of bytes that each word has to be
#define chunkSize 4096 //The default size of the heap

//Defined team name
team_t team = {
    "TPCMBA",
    "Ahmed Joyia", "aj1640",
    "Kylor Chou", "kylorc0624",
};

//Going to define the list we are using, want to use something that is able 
//to handle multiple lists sizes as that will allow for better optimization
typedef struct segLists {
    size_t bitHeader; //encodes the sizes and allocation bit
    struct segLists *prevPos; //the previous position in the list
    struct segLists *nextPos; //the next poistion in the list
} segLists;

//Declearing the array of the segLists with the defined number, around like 15 bytes
//since in doc it says should return 16 byte allignment
static segLists *freeLists[totalBins];

//Helper function that simplifes the inline caluclation I was doing earlier
//as we need to match the requirment of "always return 16-byte aligned pointers"
//which we can do by taking the bytes at each point in the fence and returning it with allocate
static inline size_t createSpace(size_t bytes, size_t spread)
{
    return bytes | spread;
}

//More helper methods
static inline size_t allocateBits(size_t bits)
{
    //Masking out the lower bits to find the allocated portion to return
    return bits & 0x1;
}

//This method is to get the total sized bits that were created but we 
//mask it down to match and return the valid bits (removing any extra uncessart bits)
static inline size_t validBits(size_t bits)
{
    return bits & ~(size_t)0xF; //(16 bit masking to match the spec)
}

//Instead of doing the neighbor calculations all in the malloc we will simplify 
//it by doing them into two helper functions that point to the header and footer first. 
static inline size_t *blockFooter(segLists *newBlock, size_t size)
{
    //This will return the allocation of the block for the segLists
    return (size_t*)((char*)newBlock + size - wordSize);
}

//For the right neighbor and left neighbor below
static inline segLists *rightNeighbor(segLists *rightBlock)
{
    return (segLists*)((char*)rightBlock + validBits(rightBlock -> bitHeader));
}

static inline segLists *leftNeighbor(segLists *leftBlock)
{
    size_t leftSize = validBits(*((size_t *)((char *)leftBlock - wordSize)));
    return (segLists*)((char*)leftBlock - leftSize);
}

//Also we make another helper method instead of constantly having to write the new header/footer
//during the allocation
static inline void writingBlockInfo(segLists *allBlocks, size_t allBytes, size_t allSpread)
{
    allBlocks -> bitHeader = createSpace(allBytes, allSpread);
    *blockFooter(allBlocks, allBytes) = allBlocks -> bitHeader;
}

//This method is used for taking the requested size block and returning
//the array index of the list that holds the block matching that size
static inline int binBlockRange(size_t request)
{
    //We do this to shorten down the searching (instead of having to start in single, massive list of blocks)
    //Instead of shortening down the search we need to expand the search into a massive list of blocks
    //to see where the request of the index is marked comapred to the minBlockSize to fill up the bits

    //We make this giant if statement instead of our previous loop because the binary traces we are having issues 
    //with have tight classes so we need to make sure every instance iteration of the request is caught
    if (request <= 32)
    {
        return 0;
    }
    if (request <= 48)
    {
        return 1;
    }
    if (request <= 64)
    {
        return 2;
    }
    if (request <= 80)
    {
        return 3;
    }
    if (request <= 96)
    {
        return 4;
    }
    if (request <= 112)
    {
        return 5;
    }
    if (request <= 128)
    {
        return 6;
    }
    if (request <= 192)
    {
        return 7;
    }
    if (request <= 256)
    {
        return 8;
    }
    if (request <= 320)
    {
        return 9;
    }
    if (request <= 512)
    {
        return 10;
    }
    if (request <= 1024)
    {
        return 11;
    }
    if (request <= 4096)
    {
        return 12;
    }
    if (request <= 16384)
    {
        return 13;
    }
    if (request <= 65536)
    {
        return 14;
    }
    if (request <= 262144)
    {
        return 15;
    }
    if (request <= 524288)
    {
        return 16;
    }
    if (request <= 1048576)
    {
        return 17;
    }
    if (request <= 4194304)
    {
        return 18;
    }

    return totalBins - 1;  //If larger we just get the last one of the total bins
}

//Another helper method as mentioned will remove the block that is found
//so that the mm_malloc doesn't find it and assign a different pointer to it
static void removeBlocks(segLists *blockRemove)
{
    assert(blockRemove != NULL);  
    int inBin = binBlockRange(validBits(blockRemove -> bitHeader));
    //We need to update all instances of what the block has
    //(i.e that next, prev cases basically)
    if (blockRemove -> prevPos != NULL)
    {
        //This ensures theat the prev position actually has a place 
        //in memory and its not deallocated or freed
        if ((void*)blockRemove->prevPos < mem_heap_lo() || 
            (void*)blockRemove->prevPos > mem_heap_hi())
        {
            //Need to catch the condition of if the prevPos
            segLists *checkNext = NULL;
            //If it can be removed and add
            if (blockRemove -> nextPos != NULL &&
                (void*)blockRemove -> nextPos >= mem_heap_lo() &&
                (void*)blockRemove -> nextPos <= mem_heap_hi())
            {
                checkNext = blockRemove -> nextPos;
            }
            freeLists[inBin] = checkNext;
            //Checks to see if the position isn't null so that when the checkNext 
            //block is removed it can null out its prev position in the list
            if (checkNext != NULL)
            {
                checkNext -> prevPos = NULL;
            }
        }
        else
        {
            //Proper linking
            blockRemove -> prevPos -> nextPos = blockRemove -> nextPos;
            //This further verifies which part of the block needs to be
            //linked as its makign sure the removed pos is opened 
            if (blockRemove -> nextPos != NULL &&
                (void*)blockRemove -> nextPos >= mem_heap_lo() &&
                (void*)blockRemove -> nextPos <= mem_heap_hi())
            {
                blockRemove -> nextPos -> prevPos = blockRemove -> prevPos;
            }
        }
    }
    else 
    {
        //Same idea we apply but having the nextPos not already filled instead
         if (freeLists[inBin] == blockRemove)
        {
            segLists *safeNextAgain = NULL;
            if (blockRemove -> nextPos != NULL &&
                (void*)blockRemove -> nextPos >= mem_heap_lo() &&
                (void*)blockRemove -> nextPos <= mem_heap_hi())
            {
                safeNextAgain = blockRemove->nextPos;
            }

            freeLists[inBin] = safeNextAgain;
            if (safeNextAgain != NULL)
            {
                safeNextAgain -> prevPos = NULL;
            }
        }
    }
    //Update any position
    blockRemove -> prevPos = NULL;
    blockRemove -> nextPos = NULL;

}

//Same concept but for adding blocks instead
static void addBlocks(segLists *blocksAdd)
{
    assert(blocksAdd != NULL); //Verify they aren't null and can be added
    assert(allocateBits(blocksAdd -> bitHeader) == 0); //Same idea
    assert(validBits(blocksAdd -> bitHeader) >= minBlockSize);

    //These are checks so that blocks that are added are within memory heap
    assert((void*)blocksAdd >= mem_heap_lo() && (void*)blocksAdd <= mem_heap_hi());

    int inBin2 = binBlockRange(validBits(blocksAdd -> bitHeader));
    //Instead of checking at positions now we want to expand
    //the memory of the list but need to verify the existing list first
    if (freeLists[inBin2] != NULL)
    {
        if ((void*)freeLists[inBin2] < mem_heap_lo() || 
            (void*)freeLists[inBin2] > mem_heap_hi())
        {
            //Need to reset the list
            freeLists[inBin2] = NULL;
        }
    }

    blocksAdd -> prevPos = NULL;
    blocksAdd -> nextPos = freeLists[inBin2]; //filling up list

    if (freeLists[inBin2] != NULL)
    {
        //Verify the list is vaild
        freeLists[inBin2] -> prevPos = blocksAdd;
    }

    freeLists[inBin2] = blocksAdd;
}

//This helper method is responsible for searching the free lists and 
//going through to see if the proper blocks in the list allocation fits at 
//first available block, preventing expanded seraches for larger allocations
static segLists *foundBlock(size_t adjustedSize)
{
    int sizeBlock = binBlockRange(adjustedSize); //Finds the bin range of block than we can use to loop
    //We now want to search the free lists, as need to go through the fits
    //and remove it, split, mark, and return the pointer 
    //through the bins and update to our segLists
    for (int z = sizeBlock; z < totalBins; z++)
    {
        segLists *matchBlock = freeLists[z]; //Fills up the foundBlock list with the bytes 

        //Instead of waiting to search through to find the block we want to verify
        //first before the secondary search it has a vaild pointer
        if (matchBlock != NULL && ((void*)matchBlock < mem_heap_lo() || (void*)matchBlock > mem_heap_hi()))
        {
            freeLists[z] = NULL; 
            continue;
        }

        //The first 4 blocks of the list to find a match
        //Keeps searching until we find a block where it has to be removed from seg
        while (matchBlock != NULL)
        {   
            //Same verify that the pointer has a vaild address to use if not then we should skip
            if ((void*)matchBlock < mem_heap_lo() || (void*)matchBlock > mem_heap_hi()) 
            {
                freeLists[z] = NULL;
                break;
            }

            size_t blockSize = validBits(matchBlock->bitHeader);
            //Check to make sure nothing in the blockSize is corrupted/causing faults
            if (blockSize == 0)
            {
                freeLists[z] = matchBlock -> nextPos;
                break;
            }

            //If we found a block that is big enough we return it
            if (allocateBits(matchBlock -> bitHeader) == 0 && blockSize >= adjustedSize) 
            {
                return matchBlock; 
            }

            //Otherwise we keep moving through the list of the foundblock and check at the next pos
            //again 
            segLists *nextBlock = matchBlock -> nextPos;
            if (nextBlock != NULL && ((void*)nextBlock < mem_heap_lo() || (void*)nextBlock > mem_heap_hi()))
            {
                nextBlock -> nextPos = NULL;
                break;
            }
            matchBlock = nextBlock;
        }
    }
    return NULL; //If we went through all the bins and found nothing we return null
}

//If the block is not found then it could possible overwrite on other allocated chunks, so we 
//need to call this helper method which catches and expands the heap
static segLists *expandHeap(size_t defaultSize)
{
    //Verify the size and allignment match the minBlock
    assert(defaultSize % ALIGNMENT == 0);
    assert(defaultSize >= minBlockSize);

    //Call the mem_sbrk() to initalize the heap space like in mm_init()
    //we use a properly aligned size when formatting the new heap
    size_t alignedSize = (defaultSize + (ALIGNMENT - 1)) & ~(size_t)(ALIGNMENT - 1);

    char *newHeap = mem_sbrk(alignedSize);
    if (newHeap == (void*) -1)
    {
        return NULL;
    }

    //Now that we called that we need to write the new heap space as a free block and add it to the list
    //First we need to write the new heap space as a free block by filling in the header and footer
    segLists *overWriteHead = (segLists*)(newHeap - wordSize);
    //Now instead of manually doing it as before we just simply call the write method
    writingBlockInfo(overWriteHead, defaultSize, 0);

    //Then we overWrite at end with intalized pointers and use mem_heap_hi() 
    //to return the address of the last vaild byte
    size_t *overWriteEnd = (size_t*)((char*)overWriteHead + defaultSize);
    *overWriteEnd = createSpace(0, 1);

    overWriteHead -> prevPos = NULL;
    overWriteHead -> nextPos = NULL;
    //Want to call the addBlocks to expand the list now
    addBlocks(overWriteHead);

    return overWriteHead; //returns the free block of the newHeap
}

//Now we take the logic of the smaller blocks that we wrote in malloc and instead create its own 
//helper method, this allows it to properly handle the mergining of free blocks and return
//the proper block via coalescing (we are taking the logic of free and applying it here instead)
static segLists *coalesceBlocks(segLists *blocks)
{
    assert(allocateBits(blocks -> bitHeader) == 0);
    size_t sizes = validBits(blocks -> bitHeader);

    assert(sizes >= minBlockSize); //Same idea as above
    assert(sizes % ALIGNMENT == 0);

    //Now we need to check each of the left, right neighbors and go through each of the 
    //cases one at a time on whether or not we need to add/write/remove blocks from them 
    //depending on the current status of how many bytes are in
    size_t leftFooters = 0;
    int leftFreed = 0;

    if ((char*)blocks > (char*)mem_heap_lo() + (4 * wordSize)) 
    {
        leftFooters = *((size_t*)((char*)blocks - wordSize));
        
        //Validate the footer looks reasonable before using it
        if (allocateBits(leftFooters) == 0 && validBits(leftFooters) >= minBlockSize)
        {
            segLists *left = leftNeighbor(blocks);
            
            //Verify left pointer is within heap bounds
            if ((void*)left >= mem_heap_lo() && (void*)left <= mem_heap_hi())
            {
                // Only coalesce if header and footer agree
                if (left -> bitHeader == leftFooters)
                {
                    leftFreed = 1;
                }
            }
        }
    }
    
    //Now we check the right neighbor as well
    segLists *right = rightNeighbor(blocks);

    //Now just how our free tackled the cases we do it here, with the first being
    //if both neighbors are allocated, meaning no coalescing since both neightbors are allocated, 
    //so the block is just added to the free list
    int rightFreed = 0;
    if ((void*) right <= mem_heap_lo() && (void*)right <= mem_heap_hi())
    {
        size_t rightAlloc = right -> bitHeader;
        size_t rightSize = validBits(rightAlloc);

        //Check to see if its allocated, and aligned with the heap properly
        size_t maxSize = (size_t)((char*)mem_heap_hi() - (char*)right + wordSize);
        int vaildSize = (rightSize >= minBlockSize) && (rightSize % ALIGNMENT == 0) 
            && (rightSize <= maxSize); 

        //If its vaild block in size
        if (vaildSize && !allocateBits(rightAlloc))
        {
            //Here we verify if its the right heap by seeing it if matches the headers/footers
            //(refactored how the old free did the searching with the neighbors basically)
            size_t *rightFooter = blockFooter(right, validBits(right -> bitHeader));
            
            //Verify footer is in heap and matches header
            if ((void*)rightFooter >= mem_heap_lo() &&
                (void*)rightFooter <= mem_heap_hi() &&
                *rightFooter == rightAlloc)
            {
                rightFreed = 1;
            }
        }
    }

    //Second case based on our previous free implementation is coalesce with the right neighbor since it is free
    if (rightFreed && !leftFreed)
    {

        //Need to do checks to make sure that the right can be reached in the free list
        //we do this by evaulting the prevPos and nextPos
        int inList = 0;
        if (right -> prevPos == NULL)
        {
            //If its in the bin then we check
            int inRightBin = binBlockRange(validBits(right -> bitHeader));
            if (freeLists[inRightBin] == right)
            {
                inList = 1;
            }
        }
        //Otherwise we do a similar check to see if its even in the heap
        //as we have been doing
        else if ((void*)right -> prevPos >= mem_heap_lo()
             && (void*)right -> prevPos <= mem_heap_hi())
        {
            inList = 1;
        }

        //The other case if it has a free header but not in the list so we 
        //need to add its curr pos to the blocks
        if (!inList)
        {
            //Same pointer reference again
            blocks->prevPos = NULL;
            blocks->nextPos = NULL;

            addBlocks(blocks);
            return blocks;
        }

        //Don't need to do the constant update of new headers and footers like before 
        removeBlocks(right);
        sizes += validBits(right -> bitHeader);
        writingBlockInfo(blocks, sizes, 0);

        //Reseting pointers
        blocks -> prevPos = NULL;
        blocks -> nextPos = NULL;

        //Adding the block then
        addBlocks(blocks);
        return blocks;
    }

    //Third case is with the left neighbor since it is free
    if (leftFreed && !rightFreed)
    {
        //Apply the same concept above but for the left side
        segLists *left = leftNeighbor(blocks);
        int inList2 = 0;

        if (left -> prevPos == NULL)
        {
            int inLeftBin = binBlockRange(validBits(left->bitHeader));
            if (freeLists[inLeftBin] == left)
            {   
                inList2 = 1;
            }
        }
        //Same idea with the check in the heap but for left
        else if ((void*)left -> prevPos >= mem_heap_lo() 
            && (void*)left -> prevPos <= mem_heap_hi())
        {   
            inList2 = 1;
        }

        if (!inList2)
        {
            blocks -> prevPos = NULL;
            blocks -> nextPos = NULL;

            addBlocks(blocks);
            return blocks;
        }

        removeBlocks(left);
        sizes += validBits(leftFooters);
        writingBlockInfo(left, sizes, 0);

        left -> prevPos = NULL;
        left -> nextPos = NULL;
        addBlocks(left);
        return left;
    }

    //Fourth case when both are freed
    if (leftFreed && rightFreed)
    {
        //Last one of colaescing with both
        segLists *left = leftNeighbor(blocks);
        removeBlocks(left);
        removeBlocks(right);

        left->prevPos = NULL;    
        left->nextPos = NULL;    
        right->prevPos = NULL;  
        right->nextPos = NULL;
        sizes += validBits(leftFooters) + validBits(right -> bitHeader);

        writingBlockInfo(left, sizes, 0);
        //Clearing pointers before adding
        left -> prevPos = NULL;
        left -> nextPos = NULL;

        addBlocks(left);
        return left;
    }

    //Last case is wheteher neither are freed so then need to be added
    blocks -> prevPos = NULL;
    blocks -> nextPos = NULL;
    addBlocks(blocks);

    return blocks;
}

//This method is performs all the proper initalizations like allocating the heap
//for both the malloc and calloc calls
int mm_init(void)
{
    //First we got to reset any of the current list heads to null
    for (int ii = 0; ii < totalBins; ii++)
    {
        freeLists[ii] = NULL;
    }

    //Need to initalize the heap space using the mem_sbrk()
    //so that after we can set up the blocks at the start and end of the heap
    char *blockStart = mem_sbrk(5 * wordSize);
    if (blockStart == NULL || blockStart == (void*) -1)
    {
        return -1;
    }

    //We do that by using fence blocks mentioned in the doc, so we allocate a tiny heap
    //region and mark the very start and very end as permenately allocated (removing edge cases)
    //Will use the helper method of the allocate to match the fence structure of the header, leftFence, space, rightFence, and end
    *(size_t* ) (blockStart + 0 * wordSize) = 0;
    *(size_t* ) (blockStart + 1 * wordSize) = 0;
    
    //Starting at the header allocation where we need to fill in the 8 bytes
    //and 16 for both right and left fences
    *(size_t*)(blockStart + 2 * wordSize) = createSpace(16, 1);
    *(size_t*)(blockStart + 3 * wordSize) = createSpace(16, 1);

    //And for the end fence we matchs the allocator due to the blockstart being 32 bits
    //(reaching the end of allocation)
    *(size_t*)(blockStart + 4 * wordSize) = createSpace(0, 1);

    //Extends the empty heap
    if (expandHeap(chunkSize) == NULL)
    {
        return -1;
    }

    return 0;
}

//This method is responisble for returning a pointer to an allocated block at the
//least size bytes (should lie within heap region and not overlap)
void *mm_malloc(size_t size)
{
    //inital check and adjusted size decleration
    if (size == 0)
    {
        return NULL;
    }

    //Check to see if size needs to be adjusted to meet the 16 and include the header/footer
    size_t matchedBlockSize = (size + 3 * wordSize + (ALIGNMENT - 1)) & ~(size_t)(ALIGNMENT - 1);
    if (matchedBlockSize < minBlockSize)
    {
        matchedBlockSize = minBlockSize;
    }

    //Instead of trying to divde the small bytes found we instead search through the lists, and see
    //if expansion of the heap is needed or not
    segLists *searchLists = foundBlock(matchedBlockSize);
    if (searchLists == NULL)
    {
        size_t expand;

        //If nothing fits then we have to expand
        if (matchedBlockSize > chunkSize)
        {
            expand = matchedBlockSize;
        }
        else 
        {
            expand = chunkSize;
        }

        //Having the list expand here
        searchLists = expandHeap(expand);
        
        //Check to make sure its not null
        if (searchLists == NULL)
        {
            return NULL;
        }
    }
    //We then take that section block and end up trying to remove it
    //to fit in the new list
    removeBlocks(searchLists);

    //Then we can take that foundBlock and compare the remainder for splitting
    size_t totalSpace = validBits(searchLists -> bitHeader);
    size_t remainder = totalSpace - matchedBlockSize;

    //Afterwards we can do the splitting of the small blocks as mentioned and then add them 
    //to our free list
    //To slice through we need to go through the total collection of the poistions of the small
    //and the similarly being allocation to the headers and footers
    if (remainder >= minBlockSize)
    {
        //Calling our write instead of manually having to declare them
        writingBlockInfo(searchLists, matchedBlockSize, 1);

        //Now we return the remainder of the free list that was split
        segLists *splitList = (segLists*)((char*)searchLists + matchedBlockSize);
        writingBlockInfo(splitList, remainder, 0);

        //Same idea with pointers
        splitList -> prevPos = NULL;
        splitList -> nextPos = NULL;
        addBlocks(splitList);
    }
    else 
    {
        //For the entire block this time
        writingBlockInfo(searchLists, matchedBlockSize, 1);
    }
    
    //Then we just return the pointer to the proper block and verify it matched
    assert((size_t)((char*)searchLists + 2 * wordSize) % ALIGNMENT == 0);
    return (void*)((char*)searchLists + 2 * wordSize); 
}

void mm_free(void *ptr)
{
    //Case where the pointer is null, so follow project specs and just return and do nothing
    if (ptr == NULL)
    {
        return;
    }

    assert(ptr >= mem_heap_lo() && ptr <= mem_heap_hi()); //Check if the pointer is within the heap bounds

    //Gets the block of the pointer and the size that needs to be freed
    //and check to make sure nothing is being double freed
    segLists *block = (segLists *)((char *)ptr - 2 * wordSize);
    if (block -> bitHeader == 0)
    {
        return;
    }

    assert(allocateBits(block->bitHeader) == 1); //Check if the block is actually allocated before freeing
    size_t blockSize = validBits(block -> bitHeader);

    assert(blockSize >= minBlockSize);

    //Then we mark the blocks as freed and handling the coalescing with new helper
    writingBlockInfo(block, blockSize, 0);
    block -> prevPos = NULL;
    block -> nextPos = NULL;

    coalesceBlocks(block);
}

void *mm_realloc(void *ptr, size_t size)
{
    //Case where the pointer is null, so follow project specs and treat it as a malloc call
    if (ptr == NULL)
    {
        return mm_malloc(size);
    }

    //Case where the size is 0, so follow project specs and treat it as a free call
    if (size == 0)
    {
        mm_free(ptr);
        return NULL;
    }

    //Get the block of the pointer and the size that needs to be reallocated
    segLists *block = (segLists *)((char *)ptr - 2 * wordSize);
    size_t blockSize = validBits(block -> bitHeader);
    assert(allocateBits(block -> bitHeader) == 1);

    //If the new size is smaller than or equal to the current block size, we need to set it
    size_t adjustedSize = (size + 3 * wordSize + (ALIGNMENT - 1)) & ~(size_t)(ALIGNMENT - 1);
    if (adjustedSize < minBlockSize)
    {
        adjustedSize = minBlockSize;
    }

    //Nowe need to check if the size already big enough, so then we might need to split
    if (adjustedSize <= blockSize)
    {
        size_t leftOver = blockSize - adjustedSize;
        if (leftOver >= minBlockSize)
        {
            writingBlockInfo(block, adjustedSize, 1);
            segLists *splitting = (segLists*)((char*)block + adjustedSize);
            writingBlockInfo(splitting, leftOver, 0);

            splitting -> prevPos = NULL;
            splitting -> nextPos = NULL;
            //Doing the coalescing of neightbors here following the same logic 
            coalesceBlocks(splitting);
        }

        //Return the same pointer since we were able to expand into the right neighbor without having to allocate a new block
        return ptr;
    }

    segLists *rightBlock = rightNeighbor(block);
    int rightFree = 0;
    size_t rightSize = 0;

    //Check the right neighbor to see if we can expand into it without having to allocate a new block
    if ((void*)rightBlock >= mem_heap_lo() && (void*)rightBlock <= mem_heap_hi())
    {
        rightFree = !allocateBits(rightBlock -> bitHeader);
        rightSize = validBits(rightBlock -> bitHeader);
    }

    //If the right neighbor is free and the combined size of the current block and the right neighbor 
    //is enough to accommodate the new size, we can expand into the right neighbor
    if (rightFree && rightSize > 0 && blockSize + rightSize >= adjustedSize)
    {
        //We need to get the combined amount and subtract it by the matchedBlock size
        //this gives us the remaining size left that we can compare
        removeBlocks(rightBlock);
        size_t combinedSize = blockSize + rightSize;
        size_t stillSizeLeft = combinedSize - adjustedSize;

        if (stillSizeLeft >= minBlockSize)
        {
            writingBlockInfo(block, adjustedSize, 1);
            segLists *diffSplit = (segLists*)((char*)block + adjustedSize);
            writingBlockInfo(diffSplit, stillSizeLeft, 0);

            diffSplit -> prevPos = NULL;
            diffSplit -> nextPos = NULL;
            addBlocks(diffSplit);
        }
        else 
        {
            writingBlockInfo(block, combinedSize, 1);
        }
        return ptr;
    }

    //If the right neighbor is free and the combined size of the current block and the 
    //right neighbor is enough to accommodate the new size at the end of the heap
    if (rightSize == 0 && !rightFree)
    {
        //Instead of removing we now take the extra
        size_t extra = adjustedSize - blockSize;

        //If the memory is more than we hit the fourth case of calculate the new block,
        //by copying the data from the old block to the new block
        char* more = mem_sbrk(extra);
        if (more == (void*) -1)
        {
            void *newPtr = mm_malloc(size); //Allocate a new block of the requested size
            //If the allocation fails, return NULL
            if (newPtr == NULL)
            {
                return NULL; // Allocation failed
            }

            size_t old = blockSize - (3 * wordSize);
            size_t copySize = old;
            //Need to check first to see if size wanted is smaller or not so we can copy
            if (size < old)
            {
                copySize = size;
            }
            
            memcpy(newPtr, ptr, copySize); // Copy the data from the old block to the new block
            mm_free(ptr); // Free the old block

            return newPtr; // Return the pointer to the newly allocated block
        }

        //The block at the end of heap needs to be removed, 
        //Otherwise we just extend the currentBlock to the new memory
        segLists *oldBlockEnd = (segLists*)((char*)block + blockSize);

        size_t oldEndSize = validBits(oldBlockEnd->bitHeader);
        int oldEndAlloc = allocateBits(oldBlockEnd->bitHeader);
        //If there we got to remove before writing again to avoid the error
        if (oldEndSize >= minBlockSize && !oldEndAlloc) 
        {
            removeBlocks(oldBlockEnd);
        }
        writingBlockInfo(block, blockSize + extra, 1);

        size_t *endBlock = (size_t*)((char*)block + blockSize + extra);
        *endBlock = createSpace(0, 1);
        return ptr;
    }

    //If its reached here we do the same thing of allocating a new block, copying, etc
    void *newPtrAgain = mm_malloc(size);
    if (newPtrAgain == NULL)
    {
        return NULL;
    }

    //Copy the size again
    size_t copySizeAgain = (blockSize - (3 * wordSize));
    
    if (size < copySizeAgain) 
    {
        copySizeAgain = size;
    }

    memcpy(newPtrAgain, ptr, copySizeAgain); // Copy the data from the old block to the new block
    mm_free(ptr); // Free the old block
    return newPtrAgain; // Return the pointer to the newly allocated block
    
}